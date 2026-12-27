# Skyward Sword on the New Nintendo 3DS. For now: the drawing test (models of the owner's disc, no game code).
cmake_minimum_required(VERSION 3.25)
project(skyward_3ds LANGUAGES C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(SW "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(OPTIONS -fno-short-enums -mword-relocations -ffunction-sections -fdata-sections)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(shaders "${SW}/render/src/shaders/scene.v.pica" "${SW}/render/src/shaders/hand.v.pica")
set(out "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${out}")
add_custom_command(OUTPUT "${out}/programs.cpp" "${out}/scene_paths.inc"
    COMMAND "${DEVKITPRO}/tools/bin/picasso" -o "${out}/programs.shbin" ${shaders}
    COMMAND Python3::Interpreter -I "${SW}/tools/check_pica_shader.py" "${out}/programs.shbin"
    COMMAND Python3::Interpreter -I "${SW}/tools/scene_paths.py" "${out}/programs.shbin" "${out}/scene_paths.inc"
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${out}/programs.shbin" "-DOUTPUT=${out}/programs.cpp" -DSYMBOL=wwVertexPrograms -P "${CMAKE_CURRENT_LIST_DIR}/embed_shader.cmake"
    DEPENDS ${shaders} "${SW}/tools/scene_paths.py" VERBATIM)
set(R "${SW}/render/src")
add_executable(prueba viewer/main.cpp viewer/model.cpp viewer/anim.cpp system/log.cpp ${R}/device.cpp ${R}/painter.cpp ${R}/program_words.c ${R}/render.cpp ${R}/video.cpp "${out}/programs.cpp")
set_target_properties(prueba PROPERTIES SUFFIX .elf)
target_include_directories(prueba PRIVATE "${SW}/render/include" "${DEVKITPRO}/libctru/include" "${out}")
target_compile_options(prueba PRIVATE ${OPTIONS} -O2 -g -Wall -Wextra -Wno-missing-field-initializers $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
set_source_files_properties(${R}/device.cpp ${R}/painter.cpp ${R}/render.cpp ${R}/video.cpp PROPERTIES COMPILE_OPTIONS -ffast-math)
set_source_files_properties(${R}/program_words.c PROPERTIES COMPILE_OPTIONS -fshort-enums)
target_link_options(prueba PRIVATE -specs=3dsx.specs -Wl,--gc-sections -Wl,--no-enum-size-warning -Wl,--no-warn-rwx-segments)
target_link_directories(prueba PRIVATE "${DEVKITPRO}/libctru/lib")
target_link_libraries(prueba PRIVATE ctru m)
set(ROMFS "${SW}/../datos/3ds/romfs" CACHE PATH "Converted models and scenes.txt")
add_custom_target(prueba_3dsx ALL
    COMMAND "${DEVKITPRO}/tools/bin/smdhtool" --create "Skyward Sword prueba" "Neburia y Link: prueba de dibujo" "estebanpdn" "${SW}/assets/icon-48.png" prueba.smdh
    COMMAND "${DEVKITPRO}/tools/bin/3dsxtool" prueba.elf prueba.3dsx --smdh=prueba.smdh "--romfs=${ROMFS}"
    DEPENDS prueba VERBATIM)
