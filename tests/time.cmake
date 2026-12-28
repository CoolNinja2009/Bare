# bare time. Only the words, the rows and the exit codes: a speed is no test, as computers differ. CMakeLists.txt includes this.
add_executable(test_time test_time.c ${PROJECT_SOURCE_DIR}/tools/bare/time.c ${PROJECT_SOURCE_DIR}/tools/bare/launch.c ${PROJECT_SOURCE_DIR}/tools/bare/report.c
               ${PROJECT_SOURCE_DIR}/tools/bare/spawn_$<IF:$<BOOL:${WIN32}>,win32,posix>.c)
target_include_directories(test_time PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_compile_options(test_time PRIVATE ${BARE_WARNINGS})
if(MSVC)
    target_compile_definitions(test_time PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(WIN32)
    target_link_libraries(test_time PRIVATE user32 shell32 advapi32)
elseif(NOT APPLE)
    target_link_libraries(test_time PRIVATE m)
endif()
add_test(NAME time COMMAND test_time)

set(cpu "first finished frame .CPU. +[0-9]+ ms +.[0-9]+-[0-9]+.")
set(gpu "first finished frame .GPU. +[0-9]+ ms +.[0-9]+-[0-9]+.")
set(left_out "\nnot measured: starting the system's window support, creating a window, the compositor, the monitor")
set(optimized "$<CONFIG:Release,RelWithDebInfo,MinSizeRel>")
set(build "startup  plain  $<IF:${optimized},release,debug>  \;$<IF:${optimized},startup,\nDebug build: slower than what users get>")
set(state "   (warm|warm .[0-9.]+ disk reads?.|partly cached .[0-9.]+ disk reads.|cache state unknown)")

cli_test(time 0 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;3\;--cpu"
         "MATCH=^startup  plain  (debug|release)  (windows|linux|macos)  3 runs\n  bare_window called +[0-9]+ ms\;${cpu}${state}\n\;${left_out}\;${build}\;\ncold start: not measured"
         "NOT_MATCH=frame .GPU\;passed\;time to visible")   # elsewhere than on Windows a line does name the GPU
cli_test(time_max 0 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1\;--cpu\;--max\;100000" "MATCH=\npassed  first finished frame .CPU.")
cli_test(time_over_max 1 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1\;--cpu\;--max\;0.001" "MATCH=\nfailed  first finished frame .CPU.")
cli_test(time_cold 2 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--cold\;--cpu" UNPRIVILEGED=ON "MATCH=cold start: not measured" "NOT_MATCH=[0-9] ms")
cli_test(time_cold_runs 2 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--cold\;--cpu\;--runs\;11" UNPRIVILEGED=ON "MATCH=--cold takes at most 10 runs")
set_tests_properties(cli_time_cold cli_time_cold_runs PROPERTIES SKIP_REGULAR_EXPRESSION "skipped: this account could really empty")
cli_test(time_canvas 2 APP=$<TARGET_FILE:app_shaders> WORD=time "ARGS=--cpu\;--runs\;2" "MATCH=first finished frame .CPU. +not measured: [^\n]*canvas" "NOT_MATCH=[0-9] ms")
# The third start, the second that counts, has no frame to measure: no numbers from the others.
cli_test(time_fails_later 2 APP=$<TARGET_FILE:app_shaders> WORD=time "ARGS=--cpu\;--runs\;4\;--\;third"
         "MATCH=^not measured  [^\n]*: start 2 of 4 had no finished frame: [^\n]*canvas" "NOT_MATCH=[0-9] ms")
cli_test(time_early 2 APP=$<TARGET_FILE:app_early> WORD=time "ARGS=--cpu\;--runs\;1" "MATCH=not measured  [^\n]*before its first frame was finished" "NOT_MATCH=[0-9] ms")
cli_test(time_crash 2 APP=$<TARGET_FILE:app_crash> WORD=time "ARGS=--cpu\;--runs\;1\;--\;late" "MATCH=crashed  [^\n]*while closing, after its first frame")
cli_test(time_bad_runs 2 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;0" "MATCH=--runs needs")
cli_test(time_bad_max 2 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--max\;soon" "MATCH=--max needs")
cli_test(time_cpu_and_gpu 2 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--cpu\;--gpu" "MATCH=not both")
cli_test(runs_is_for_time 2 APP=$<TARGET_FILE:app_plain> "ARGS=--runs\;3" "MATCH=unknown option --runs")

set(not_theirs "users of this system get the GPU's frame")
if(WIN32)
    cli_test(time_cpu_alone 0 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1\;--cpu" "NOT_MATCH=${not_theirs}")
else()
    cli_test(time_cpu_alone 0 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1\;--cpu" "MATCH=${not_theirs}")
endif()

# What a computer without a GPU says. Users get the CPU's frame on Windows, and nowhere else.
if(WIN32)
    cli_test(time_no_gpu 0 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1\;--max\;100000" "ENVIRONMENT=SDL_GPU_DRIVER=none"
             "MATCH=${cpu}\;first finished frame .GPU. +not measured: \;\npassed  first finished frame .CPU." "NOT_MATCH=not what users get here")
else()
    cli_test(time_no_gpu 2 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1\;--max\;100000" "ENVIRONMENT=SDL_GPU_DRIVER=none"
             "MATCH=${cpu}[^\n]*not what users get here\;first finished frame .GPU. +not measured: \;\nnot measured  --max" NOT_MATCH=passed)
endif()
cli_test(time_gpu 0 APP=$<TARGET_FILE:app_plain> WORD=time "ARGS=--runs\;1" "MATCH=${gpu}${state}\n\;${left_out}")
cli_test(time_gpu_canvas 0 APP=$<TARGET_FILE:app_shaders> WORD=time "ARGS=--runs\;1\;--gpu" "MATCH=${gpu}" "NOT_MATCH=CPU")
set_tests_properties(cli_time_gpu cli_time_gpu_canvas PROPERTIES RESOURCE_LOCK gpu
                     SKIP_REGULAR_EXPRESSION "there is no GPU for --gpu|--gpu is not supported on macOS yet")
# All starts share one, which goes in the end with all that the app left there.
cli_test(time_in_a_home_of_its_own 0 ${home} WORD=time "ARGS=--cpu\;--runs\;2\;--\;write\;log.txt" "MATCH=${cpu}" "NOT_MATCH=couldn't delete")
