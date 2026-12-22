cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Configure out of tree: cmake -S . -B build/release")
endif()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS sevenbridge.h)
file(STRINGS sevenbridge.h version_line REGEX "^#define SEVENBRIDGE_VERSION ")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" module_version "${version_line}")
project(SevenBridge VERSION "${module_version}" LANGUAGES C)

include(cmake/PHP.cmake)

add_library(sevenbridge MODULE sevenbridge.c aliases.c standard.c methods.c optional.c modules.c dates.c mbregex.c regex.c rijndael.c sevenbridge.h)
set_target_properties(sevenbridge PROPERTIES
    PREFIX ""
    C_STANDARD 11
    C_STANDARD_REQUIRED YES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/modules"
)
target_compile_definitions(sevenbridge PRIVATE COMPILE_DL_SEVENBRIDGE=1)
target_include_directories(sevenbridge SYSTEM PRIVATE
    "${php_include}" "${php_include}/main" "${php_include}/Zend"
    "${php_include}/TSRM" "${php_include}/ext" "${php_include}/ext/date/lib"
)

if(WIN32)
    set_target_properties(sevenbridge PROPERTIES PREFIX "php_" MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    target_link_libraries(sevenbridge PRIVATE "${php_library}")
    target_compile_definitions(sevenbridge PRIVATE PHP_WIN32 ZEND_WIN32 ZEND_DEBUG=0 _CRT_SECURE_NO_WARNINGS)
    if(php_threading STREQUAL "ts")
        target_compile_definitions(sevenbridge PRIVATE ZTS=1)
    endif()
    target_compile_options(sevenbridge PRIVATE /GS /guard:cf /utf-8)
    target_link_options(sevenbridge PRIVATE /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /INCREMENTAL:NO)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_options(sevenbridge PRIVATE -Wall -Wextra -Wno-unused-parameter
        -Werror=implicit-function-declaration -fstack-protector-strong)
    target_compile_definitions(sevenbridge PRIVATE _GNU_SOURCE "$<$<CONFIG:Release>:_FORTIFY_SOURCE=2>")
    target_link_options(sevenbridge PRIVATE "LINKER:-z,relro,-z,now,-z,noexecstack")
endif()

enable_testing()
list(APPEND php_command -d "extension=\"$<TARGET_FILE:sevenbridge>\"")
add_test(NAME module COMMAND ${php_command} --ri sevenbridge)
add_test(NAME regression COMMAND ${php_command} "${PROJECT_SOURCE_DIR}/tests/run.php")
add_test(NAME removed COMMAND ${php_command} "${PROJECT_SOURCE_DIR}/tests/removed.php")
if(WIN32 AND EXISTS "${php_dir}/ext/php_gmp.dll" AND EXISTS "${php_dir}/ext/php_gd.dll" AND EXISTS "${php_dir}/ext/php_ldap.dll")
    add_test(NAME optional COMMAND ${php_command} -d "extension=\"${php_dir}/ext/php_gmp.dll\""
        -d "extension=\"${php_dir}/ext/php_gd.dll\"" -d "extension=\"${php_dir}/ext/php_ldap.dll\""
        "${PROJECT_SOURCE_DIR}/tests/optional.php")
    set_tests_properties(optional PROPERTIES TIMEOUT 60 FAIL_REGULAR_EXPRESSION "PHP Startup:|Unable to load dynamic library|Fatal error:")
endif()
add_test(NAME disabled COMMAND ${php_command}
    -d disable_functions=mb_ereg,each,utf8_encode,mcrypt_encrypt "${PROJECT_SOURCE_DIR}/tests/disabled.php")
add_test(NAME ecb COMMAND ${php_command}
    -d sevenbridge.allow_ecb_encrypt=1 "${PROJECT_SOURCE_DIR}/tests/ecb.php")
set_tests_properties(module regression removed disabled ecb PROPERTIES
    TIMEOUT 60 FAIL_REGULAR_EXPRESSION "PHP Startup:|Unable to load dynamic library|Fatal error:")

add_custom_target(check
    COMMAND "${CMAKE_CTEST_COMMAND}" -C "$<CONFIG>" --output-on-failure --no-tests=error
    DEPENDS sevenbridge USES_TERMINAL VERBATIM
)

file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/30-sevenbridge.ini" CONTENT "extension=$<TARGET_FILE_NAME:sevenbridge>\n")
install(TARGETS sevenbridge LIBRARY DESTINATION .)
install(FILES LICENSE NOTICE DESTINATION .)
install(FILES "${CMAKE_BINARY_DIR}/30-sevenbridge.ini" DESTINATION conf.d)
install(FILES tests/compat.php tests/run.php tests/removed.php tests/optional.php tests/disabled.php tests/ecb.php DESTINATION tests)
install(FILES tools/inventory.php DESTINATION tools)
install(FILES tools/upgrade/composer.json tools/upgrade/composer.lock tools/upgrade/Converter.php
    tools/upgrade/upgrade.php tools/upgrade/test.php DESTINATION tools/upgrade)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "SevenBridge-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}-php${php_abi}")
set(CPACK_PACKAGE_DIRECTORY "${PROJECT_SOURCE_DIR}/dist")
set(CPACK_PACKAGE_CHECKSUM SHA256)
include(CPack)
