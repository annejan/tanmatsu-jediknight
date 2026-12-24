// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Draws a polygon for the software renderer, in place of the functions that
// upstream makes from rdZRaster_ngon.h. Included in the middle of the patched
// Raster/rdZRaster.c, whose types and names it uses. jkp_raster chooses.
//
// The same rules for which pixels belong to a polygon, but:
// - the polygon's two sides are stepped from line to line; upstream searches
//   all its edges on each line;
// - perspective is exact at every 16th pixel and linear between;
// - depth is 16 bits: the top of the float 1/z, which is as exact at a
//   distance as nearby (1 in 4096), so the buffer is half as large and fits
//   in internal RAM.

static uint16_t* jkp_depth;
static int       jkp_depth_width, jkp_depth_height;

// 1/z from 2^-9 to 2^7: 4 bits of exponent and 12 of fraction.
#define JKP_DEPTH_BASE ((127 - 9) << 12)

static bool jkp_depth_clear(int w, int h) {
    if (!jkp_raster) return false;
    if (jkp_depth == NULL || w != jkp_depth_width || h != jkp_depth_height) {
        static int points;
        if (jkp_depth != NULL && w * h > points) return false;
        if (jkp_depth == NULL) {
            points    = w * h > JKP_WIDE_WIDTH * 200 ? w * h : JKP_WIDE_WIDTH * 200;
            jkp_depth = jkp_fast_alloc(points * 2, "depth");
        }
        jkp_depth_width  = w;
        jkp_depth_height = h;
    }
    memset(jkp_depth, 0, w * h * 2);
    return true;
}

typedef struct {
    float x, oow, uow, vow, light;
} jkp_side_t;

typedef struct {
    uint8_t*       row;
    uint16_t*      depth;
    const uint8_t* texels;
    const uint8_t* light;  // 256 bytes a level
    const uint8_t* trans;
    uint32_t       u_mask, v_mask, v_shift;
} jkp_line_t;

// `n` pixels from x with linear texture coordinates (16.16).
static inline __attribute__((always_inline)) float jkp_run(const jkp_line_t* line, int x, int n, float oow, float doow,
                                                           int32_t u, int32_t v, int32_t du, int32_t dv, int32_t* light_at,
                                                           int32_t dlight, bool gouraud, bool masked, bool translucent) {
    uint8_t*       out    = line->row + x;
    uint16_t*      depth  = line->depth + x;
    const uint8_t* texels = line->texels;
    const uint8_t* light  = line->light;
    const uint8_t* trans  = line->trans;
    const uint32_t um = line->u_mask, vm = line->v_mask, vs = line->v_shift;
    int32_t        level = *light_at;
    uint8_t*       end   = out + n;
    do {
        union {
            float   f;
            int32_t i;
        } bits           = {oow};
        const int32_t z  = (bits.i >> 11) - JKP_DEPTH_BASE;
        if (z > (int32_t)*depth) {
            uint32_t texel = texels[(((uint32_t)v >> vs) & vm) | (((uint32_t)u >> 16) & um)];
            if (!masked || texel != 0) {
                texel = light[gouraud ? (((uint32_t)level >> 8) & 0x3f00) | texel : texel];
                if (translucent) texel = trans[texel * 256 + *out];
                *out   = (uint8_t)texel;
                *depth = (uint16_t)z;
                JKP_COUNT(written, 1);
            }
        }
        u += du;
        v += dv;
        if (gouraud) level += dlight;
        oow += doow;
        depth++;
    } while (++out != end);
    *light_at = level;
    return oow;
}

static inline __attribute__((always_inline)) void jkp_polygon(const rdZVertex* verts, int count, const rdZRasterState* st,
                                                              bool affine, bool gouraud, bool masked, bool translucent) {
    static const float parts[17] = {0,        1.0f,     1.0f / 2,  1.0f / 3,  1.0f / 4,  1.0f / 5,  1.0f / 6,  1.0f / 7, 1.0f / 8,
                                    1.0f / 9, 1.0f / 10, 1.0f / 11, 1.0f / 12, 1.0f / 13, 1.0f / 14, 1.0f / 15, 1.0f / 16};
    const rdCanvas* canvas = rdCamera_g_pCurCamera->pCanvas;
    const tVBuffer* buffer = canvas->pVBuffer;
    const int       width  = buffer->format.width, stride = buffer->format.rowSize;
    const float     scale  = 65536.0f / (float)(1 << st->mip);
    jkp_line_t      line   = {.texels = st->pTexels, .light = st->pLightBase, .trans = st->pTransTable,
                              .u_mask = st->mipW - 1};
    const int       shift  = 31 - __builtin_clz(st->mipStride);
    line.v_shift           = 16 - shift;
    line.v_mask            = (uint32_t)(st->mipH - 1) << shift;

    int   top    = 0;
    float bottom = verts[0].sy;
    for (int i = 1; i < count; i++) {
        if (verts[i].sy < verts[top].sy) top = i;
        if (verts[i].sy > bottom) bottom = verts[i].sy;
    }
    JKP_COUNT(faces, 1);
    int y = (int)verts[top].sy, y_end = (int)bottom;
    if ((float)y < verts[top].sy) y++;
    if ((float)y_end < bottom) y_end++; // lines up to, not including, this one
    if (y < canvas->yStart) y = canvas->yStart;
    if (y_end > canvas->heightMinusOne + 1) y_end = canvas->heightMinusOne + 1;

    // The two sides, each with the vertex it goes to and its steps per line.
    jkp_side_t side[2], step[2];
    int        at[2]   = {top, top};
    int        left[2] = {count, count}; // edges that remain, against endless polygons
    float      until[2] = {-1e30f, -1e30f};
    uint8_t*   row     = (uint8_t*)buffer->surface_lock_alloc + y * stride;
    uint16_t*  depth   = jkp_depth + y * jkp_depth_width;

    for (; y < y_end; y++, row += stride, depth += jkp_depth_width) {
        const float fy = (float)y;
        for (int s = 0; s < 2; s++) {
            if (fy < until[s]) {
                side[s].x += step[s].x;
                side[s].oow += step[s].oow;
                side[s].uow += step[s].uow;
                side[s].vow += step[s].vow;
                side[s].light += step[s].light;
                continue;
            }
            const rdZVertex *a, *b;
            do {
                if (left[s]-- == 0) return;
                a     = &verts[at[s]];
                at[s] = s ? (at[s] + 1 == count ? 0 : at[s] + 1) : (at[s] == 0 ? count - 1 : at[s] - 1);
                b     = &verts[at[s]];
            } while (b->sy <= fy);
            const float inv = 1.0f / (b->sy - a->sy), t = fy - a->sy;
            const float au = affine ? a->u : a->uOverW, bu = affine ? b->u : b->uOverW;
            const float av = affine ? a->v : a->vOverW, bv = affine ? b->v : b->vOverW;
            step[s].x      = (b->sx - a->sx) * inv;
            step[s].oow    = (b->oneOverW - a->oneOverW) * inv;
            step[s].uow    = (bu - au) * inv;
            step[s].vow    = (bv - av) * inv;
            step[s].light  = (b->intensity - a->intensity) * inv;
            side[s].x      = a->sx + step[s].x * t;
            side[s].oow    = a->oneOverW + step[s].oow * t;
            side[s].uow    = au + step[s].uow * t;
            side[s].vow    = av + step[s].vow * t;
            side[s].light  = a->intensity + step[s].light * t;
            until[s]       = b->sy;
        }
        const jkp_side_t *l = &side[0], *r = &side[1];
        if (r->x < l->x) {
            l = &side[1];
            r = &side[0];
        }
        int x = (int)l->x, x_end = (int)r->x;
        if ((float)x < l->x) x++;
        if ((float)x_end < r->x) x_end++;
        if (x < 0) x = 0;
        if (x_end > width) x_end = width;
        int n = x_end - x;
        if (n <= 0) continue;
        JKP_COUNT(spans, 1);
        JKP_COUNT(tested, n);

        const float inv = 1.0f / (r->x - l->x), t = (float)x - l->x;
        const float doow = (r->oow - l->oow) * inv, duow = (r->uow - l->uow) * inv, dvow = (r->vow - l->vow) * inv;
        float       oow = l->oow + doow * t, uow = l->uow + duow * t, vow = l->vow + dvow * t;
        int32_t     light = 0, dlight = 0;
        if (gouraud) {
            const float dl = (r->light - l->light) * inv;
            float       from = l->light + dl * t, to = from + dl * (float)(n - 1);
            from   = from < 0 ? 0 : from > 63.99f ? 63.99f : from;
            to     = to < 0 ? 0 : to > 63.99f ? 63.99f : to;
            light  = (int32_t)(from * 65536.0f);
            dlight = n > 1 ? (int32_t)((to * 65536.0f - (float)light) / (float)(n - 1)) : 0;
        }
        line.row   = row;
        line.depth = depth;
        if (affine) {
            jkp_run(&line, x, n, oow, doow, (int32_t)(uow * scale), (int32_t)(vow * scale), (int32_t)(duow * scale),
                    (int32_t)(dvow * scale), &light, dlight, gouraud, masked, translucent);
            continue;
        }
        float w = scale / oow, u = uow * w, v = vow * w;
        for (;;) {
            // To the first pixel of the next 16, or to the last of the line.
            const int   far_away = n > 16 ? 16 : n - 1;
            const int   len      = n > 16 ? 16 : n;
            const float f        = (float)far_away;
            uow += duow * f;
            vow += dvow * f;
            w                 = scale / (oow + doow * f);
            const float u_end = uow * w, v_end = vow * w, part = parts[far_away];
            oow = jkp_run(&line, x, len, oow, doow, (int32_t)u, (int32_t)v, (int32_t)((u_end - u) * part),
                          (int32_t)((v_end - v) * part), &light, dlight, gouraud, masked, translucent);
            if ((n -= len) <= 0) break;
            x += len;
            u = u_end;
            v = v_end;
        }
    }
}

#define JKP_POLYGON(name, affine, gouraud, masked, translucent)                                                     \
    static JKP_HOT void name(const rdZVertex* verts, int count, const rdZRasterState* st) {                         \
        jkp_polygon(verts, count, st, affine, gouraud, masked, translucent);                                        \
    }
JKP_POLYGON(jkp_affine_lit, true, false, false, false)
JKP_POLYGON(jkp_affine_gouraud, true, true, false, false)
JKP_POLYGON(jkp_persp_lit, false, false, false, false)
JKP_POLYGON(jkp_persp_gouraud, false, true, false, false)
JKP_POLYGON(jkp_masked_lit, false, false, true, false)
JKP_POLYGON(jkp_masked_gouraud, false, true, true, false)
JKP_POLYGON(jkp_trans_lit, false, false, false, true)
JKP_POLYGON(jkp_trans_gouraud, false, true, false, true)
JKP_POLYGON(jkp_both_lit, false, false, true, true)
JKP_POLYGON(jkp_both_gouraud, false, true, true, true)

static void jkp_dispatch(const rdZVertex* verts, int count, const rdZRasterState* st_in, bool solid, bool affine, bool masked,
                         bool translucent, int shade) {
    static uint8_t same[256];
    static uint8_t color;
    rdZRasterState st = *st_in;
    if (jkp_depth == NULL || rdCamera_g_pCurCamera->pCanvas->pVBuffer->format.width != jkp_depth_width) return;
    if (same[1] == 0)
        for (int i = 0; i < 256; i++) same[i] = i;
    if (solid) {
        color        = st.solidColor;
        st.pTexels   = &color;
        st.mip       = 0;
        st.mipW      = st.mipH = st.mipStride = 1;
        affine       = true;
        masked       = false;
    }
    if (shade == RDZ_FLAT) st.pLightBase = same;
    if (shade == RDZ_LIT) {
        int level = (int)verts[0].intensity;
        st.pLightBase += 256 * (level < 0 ? 0 : level > 63 ? 63 : level);
    }
    const bool gouraud = shade == RDZ_GOURAUD;
    if (!masked && !translucent) {
        if (affine) (gouraud ? jkp_affine_gouraud : jkp_affine_lit)(verts, count, &st);
        else (gouraud ? jkp_persp_gouraud : jkp_persp_lit)(verts, count, &st);
    } else if (masked && translucent) (gouraud ? jkp_both_gouraud : jkp_both_lit)(verts, count, &st);
    else if (masked) (gouraud ? jkp_masked_gouraud : jkp_masked_lit)(verts, count, &st);
    else (gouraud ? jkp_trans_gouraud : jkp_trans_lit)(verts, count, &st);
}
