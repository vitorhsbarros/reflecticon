# The DN780 plugin, as VT Reverb DN780. Hosts key saved sessions on the manufacturer and plugin
# codes: never change them once released. VtAu is VT's manufacturer code (VT Reverb Quadra uses it);
# VtDn keeps it apart from upstream reflecticon's DN780 (Rflx Dn78), so both can be installed.
add_machine_plugin(dn780
    PRODUCT_NAME "VTReverbDN780"
    PLUGIN_NAME "VT Reverb DN780"
    COMPANY_NAME "VT"
    BUNDLE_ID "com.vt.reverbdn780"
    MANUFACTURER_CODE VtAu
    PLUGIN_CODE VtDn
    VST3_CATEGORIES Fx Reverb
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/plugin/dn780_plugin.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/plugin/dn780_machine.cpp)

# check_machine ROM_DIR: the machine through the kit's generic host checks, the readouts against
# the video settings, the factory presets. JUCE-free.
add_executable(dn780_check_machine tests/check_machine.cpp plugin/dn780_machine.cpp)
target_compile_options(dn780_check_machine PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/O2,-O2 -g -Wall>)
