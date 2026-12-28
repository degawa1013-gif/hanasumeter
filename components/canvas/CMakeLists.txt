# Canvas 2D と JavaScript（車にも Muse にも依存しない）
set(JS third_party/quickjs)
idf_component_register(
    SRCS "canvas2d.c" "canvas_paint.c" "canvas_font.c" "canvas_color.c" "canvas_png.c" "canvas_image.c" "canvas_js.c" "canvas_pool.c" "canvas_sci.c" "canvas_shared.c" "canvas_trial.c" "canvas_bench.c"
         "${JS}/quickjs.c" "${JS}/libregexp.c" "${JS}/libunicode.c" "${JS}/dtoa.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "." "${JS}"
    PRIV_REQUIRES heap esp_rom esp_hw_support
    EMBED_TXTFILES "prelude.js"
    LDFRAGMENTS "linker.lf"
)
target_compile_definitions(${COMPONENT_LIB} PUBLIC FP_NO_TTF PRIVATE CJS_NG=1 _GNU_SOURCE NDEBUG)
if(DEFINED ENV{HANA_EMULATE})
    target_compile_definitions(${COMPONENT_LIB} PUBLIC C2D_PLAIN_MATH=1)
endif()
# IDF は switch の表引きを止めている。インタープリタと塗りには効くので、ここだけ戻す。LX6 は半端な番地の語をそのまま読めるので、それも許す
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -fjump-tables -ftree-switch-conversion -fno-strict-aliasing -mno-strict-align -Wno-missing-field-initializers)
set_source_files_properties("canvas_paint.c" PROPERTIES COMPILE_OPTIONS "-O3;-fno-math-errno;-fno-trapping-math")
set_source_files_properties("${JS}/quickjs.c" "${JS}/libregexp.c" "${JS}/libunicode.c" "${JS}/dtoa.c" PROPERTIES COMPILE_OPTIONS "-w;-include;${CMAKE_CURRENT_LIST_DIR}/engine_port.h")
# quickjs の本体は、よくある画面を動かした記録（third_party/quickjs/profile。作り方は tools/pgo/make.sh）を使って組む。通らない道は小さく、後ろへ。
# 記録は、同じソース・同じ指定・同じコンパイラのときだけ効く（ずれた関数は、記録なしで組まれるだけ）
set(OBJ "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/${COMPONENT_LIB}.dir/${JS}")
set_source_files_properties("${JS}/quickjs.c" "${JS}/dtoa.c" PROPERTIES COMPILE_OPTIONS
    "-w;-include;${CMAKE_CURRENT_LIST_DIR}/engine_port.h;--param=profile-func-internal-id=1;-fprofile-use=${CMAKE_CURRENT_LIST_DIR}/${JS}/profile;-fprofile-prefix-path=${OBJ};-freorder-blocks")

# prelude.js を、組むときに PC の上でエンジンの命令に訳しておく（起動のたびに訳すと 0.2 秒近くかかる）。PC に gcc が無ければ空のまま入れ、本体が元の文から読む
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    find_program(HOST_CC NAMES gcc cc clang)
    set(BC "${CMAKE_CURRENT_BINARY_DIR}/prelude.bin")
    set(Q "${CMAKE_CURRENT_LIST_DIR}/${JS}")
    if(HOST_CC)
        add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/prelude_bc" DEPENDS tools/prelude_bc.c ${JS}/quickjs.c ${JS}/quickjs-opcode.h ${JS}/quickjs-atom.h
            COMMAND ${HOST_CC} -O1 -w -D_GNU_SOURCE -DNDEBUG -funsigned-char -fno-strict-aliasing -I${Q} -o prelude_bc ${CMAKE_CURRENT_LIST_DIR}/tools/prelude_bc.c ${Q}/quickjs.c ${Q}/libregexp.c ${Q}/libunicode.c ${Q}/dtoa.c -lm -lpthread
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
        add_custom_command(OUTPUT "${BC}" DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/prelude_bc" prelude.js
            COMMAND "${CMAKE_CURRENT_BINARY_DIR}/prelude_bc" "${CMAKE_CURRENT_LIST_DIR}/prelude.js" "${BC}" prelude.js VERBATIM)
    else()
        file(WRITE "${BC}" "-")
    endif()
    target_add_binary_data(${COMPONENT_LIB} "${BC}" BINARY)
endif()
