-- set minimum xmake version
set_xmakever("2.8.2")

-- Local git submodule: https://github.com/alandtse/CommonLibVR.git (branch: ng)
includes("lib/commonlibsse-ng")

set_project("RevertFlags")
set_version("0.1.0")
set_license("MIT")

set_languages("c++23")
set_warnings("allextra")

add_rules("mode.debug", "mode.releasedbg", "mode.release")
add_rules("plugin.vsxmake.autoupdate")
add_rules("plugin.compile_commands.autoupdate", {
    outputdir = ".vscode"
})

add_requires("minhook")

target("RevertFlags")
    set_kind("shared")
    add_deps("commonlibsse-ng")
    add_packages("minhook")

    add_rules("commonlibsse-ng.plugin", {
        name = "RevertFlags",
        author = "SimonLSP",
        description = "Standalone SKSE64 plugin to probe and revert stale kFlags bits across hot save reloads."
    })

    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/pch.h")
    add_cxxflags("/analyze", "/we26800")

    add_installfiles("config/RevertFlags.ini", { prefixdir = "SKSE/Plugins" })
