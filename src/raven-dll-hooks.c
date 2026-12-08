/* Provide the two hooks referenced by the same Raven patch as the Lua 5.4 build. */
typedef void* (__cdecl *OpenVulkan)(void);
typedef void (__cdecl *Presented)(void);
static OpenVulkan open_vulkan;
static Presented on_present;

__declspec(dllexport) void __cdecl RavenHelloSetHooks(OpenVulkan open, Presented present) {
    open_vulkan = open;
    on_present = present;
}
void* ravenhello_open_vulkan(void) { return open_vulkan ? open_vulkan() : 0; }
void ravenhello_vulkan_presented(void) { if (on_present) on_present(); }
