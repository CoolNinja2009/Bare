# Bare for other languages: the shared library, and the tests of each language's layer. BARE_BUILD_SHARED turns it on.

# Not called bare: with MSVC its import library would overwrite the static bare.lib.
add_library(bare_shared SHARED shared.c)
target_link_libraries(bare_shared PRIVATE bare bare_core)
set_target_properties(bare_shared PROPERTIES LINK_LIBRARY_OVERRIDE "WHOLE_ARCHIVE,bare,bare_core")
set(lists ${CMAKE_CURRENT_SOURCE_DIR}/exports)
if(WIN32)
    target_sources(bare_shared PRIVATE ${lists}/bare_shared.def)
    set_target_properties(bare_shared PROPERTIES PREFIX "")
    if(MINGW)
        target_link_options(bare_shared PRIVATE -static)   # it needs only DLLs that Windows has
    endif()
elseif(APPLE)
    target_link_options(bare_shared PRIVATE "LINKER:-exported_symbols_list,${lists}/bare_shared.exp")
    set_target_properties(bare_shared PROPERTIES LINK_DEPENDS ${lists}/bare_shared.exp)
else()
    target_link_options(bare_shared PRIVATE "LINKER:--version-script=${lists}/bare_shared.map")
    set_target_properties(bare_shared PROPERTIES LINK_DEPENDS ${lists}/bare_shared.map)
endif()
install(TARGETS bare_shared RUNTIME DESTINATION bin LIBRARY DESTINATION lib ARCHIVE DESTINATION lib)

if(NOT BARE_BUILD_TESTS)
    return()
endif()

# How the C compiler lays bare.h out, printed for the other languages to compare with.
add_executable(bare_abi abi/abi.c)
target_include_directories(bare_abi PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(bare_abi PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

find_package(Python3 3.10 COMPONENTS Interpreter)

set(python_env "BARE_LIBRARY=$<TARGET_FILE:bare_shared>;BARE_ABI=$<TARGET_FILE:bare_abi>;PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/python;PYTHONDONTWRITEBYTECODE=1;PYTHONIOENCODING=utf-8")

# bare_python_test(name file): a unittest file. It shows as not run when there is no Python; exit code 77 is a skip.
function(bare_python_test name file)
    if(NOT Python3_Interpreter_FOUND)
        add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} -E false)
        set_tests_properties(${name} PROPERTIES DISABLED TRUE)
        return()
    endif()
    add_test(NAME ${name} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${file})
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 ENVIRONMENT "${python_env}")
endfunction()

# bare_python_app(name): an app of python/tests/apps, driven by the script of the same name. Nothing shows on the desktop.
function(bare_python_app name)
    if(NOT Python3_Interpreter_FOUND OR NOT TARGET bare_cli OR NOT BARE_TESTABLE)
        add_test(NAME python_app_${name} COMMAND ${CMAKE_COMMAND} -E false)
        set_tests_properties(python_app_${name} PROPERTIES DISABLED TRUE)
        return()
    endif()
    set(tests ${CMAKE_CURRENT_SOURCE_DIR}/python/tests)
    add_test(NAME python_app_${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMAND bare_cli test ${Python3_EXECUTABLE} ${tests}/scripts/${name}.test ${ARGN} -- ${tests}/apps/${name}.py)
    set_tests_properties(python_app_${name} PROPERTIES TIMEOUT 120 ENVIRONMENT "${python_env}")
endfunction()

bare_python_test(bindings_generator tests/test_generator.py)
bare_python_test(bindings_exports tests/test_exports.py)

foreach(name abi lib call doc widgets window)
    bare_python_test(python_${name} python/tests/test_${name}.py)
endforeach()
foreach(name ids broken repl form handy editor two_windows run media)
    bare_python_app(${name})
endforeach()

if(Python3_Interpreter_FOUND AND TARGET bare_cli AND TARGET widgets AND BARE_TESTABLE)
    add_test(NAME python_parity WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMAND ${CMAKE_COMMAND} -DBARE=$<TARGET_FILE:bare_cli> -DAPP=$<TARGET_FILE:widgets> -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/widgets.test
            "-DOTHER=${Python3_EXECUTABLE};--;${CMAKE_CURRENT_SOURCE_DIR}/python/examples/widgets.py" -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/parity.cmake)
    set_tests_properties(python_parity PROPERTIES TIMEOUT 120 ENVIRONMENT "${python_env}")
endif()
