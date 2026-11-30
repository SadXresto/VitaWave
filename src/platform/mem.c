// Heap sizing for the Vita link. newlib takes these from the binary, and the
// default is too small for two 1024x1024 font atlases plus artwork decode
// buffers: when malloc starts returning NULL the UI keeps drawing anyway and
// the GPU ends up with uninitialised texture memory.
#include <psp2/types.h>

// 96 MB is comfortably above the ~20 MB the app actually holds and well inside
// what the PCH-1000 can hand a user application on any firmware.
unsigned int _newlib_heap_size_user = 96 * 1024 * 1024;
