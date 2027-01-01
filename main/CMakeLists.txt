# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
idf_component_register(
	SRCS
		"main.c"
		"entry.c"
		"message.c"
	PRIV_REQUIRES
		esp_app_format
		fatfs
		nvs_flash
		badge-bsp
		pax-gfx
		jk
		tpk_audio
		tpk_sdlog
		tpk_crashlog
	INCLUDE_DIRS
		"."
)
if(JKP_TEST)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE JKP_TEST=1 LOG_LOCAL_LEVEL=ESP_LOG_INFO)
endif()
if(JKP_RELEASE)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE JKP_RELEASE=1)
endif()

# entry.c runs before ESP-IDF's own start-up code.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-e,jkp_call_start_cpu0" "-Wl,-u,jkp_call_start_cpu0")
