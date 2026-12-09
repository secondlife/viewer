# -*- cmake -*-

project(llplugin)

include(00-Common)

# What's left here is deliberately tiny: just the shared media-event/priority
# vocabulary (llpluginclassmediaowner.h, llmediapriority.h) that both the
# legacy CEF/LibVLC plugins and the embedded browser spoke. The actual
# plugin/IPC engine this library used to contain (LLPluginClassMedia,
# LLPluginInstance, LLPluginMessage*, LLPluginProcessChild/Parent,
# LLPluginSharedMemory) was removed once the embedded browser replaced the
# legacy plugins end-to-end and every call site into that engine was
# confirmed unreachable (see the legacy-plugin-removal audit referenced from
# the viewer's own memory notes). Header-only now -- no sources to compile.
set(llplugin_HEADER_FILES
    CMakeLists.txt
    llmediapriority.h
    llpluginclassmediaowner.h
    )

add_library (llplugin INTERFACE)
target_sources(llplugin INTERFACE ${llplugin_HEADER_FILES})
target_include_directories( llplugin  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})
