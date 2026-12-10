#pragma once
// Include this in exactly one .cpp of each executable (the file with main()).
// On laptops with two GPUs (Intel/AMD integrated + NVIDIA/AMD dedicated), these exported
// symbols tell the drivers to run the program on the high-performance GPU.
#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
