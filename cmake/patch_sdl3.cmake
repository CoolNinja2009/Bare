# Runs in the source folder of SDL3 (CMakeLists.txt). SDL checks for Direct3D 12 with a device on the high-performance
# adapter, also when the app asks for the low-power one, and that wakes the discrete GPU of a laptop. With this change the
# check uses the adapter that the app asks for. Remove it when SDL does this itself.
set(file src/gpu/d3d12/SDL_gpu_d3d12.c)
set(old "\n            DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,")
set(new "\n            SDL_GetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, false) ? DXGI_GPU_PREFERENCE_MINIMUM_POWER : DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,")
file(READ ${file} text)
string(FIND "${text}" "${new}" done)
if(done GREATER -1)
    return()
endif()
string(FIND "${text}" "${old}" at)
if(at EQUAL -1)
    message(FATAL_ERROR "patch_sdl3.cmake: ${file} of this SDL version is different. Look at D3D12_PrepareDriver.")
endif()
string(REPLACE "\r" "" text "${text}")
string(REPLACE "${old}" "${new}" text "${text}")
file(WRITE ${file} "${text}")
