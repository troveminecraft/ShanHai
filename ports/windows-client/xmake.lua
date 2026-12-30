-- Relative dependency paths also support a checkout beneath non-ASCII parents.
set_targetdir(path.join(get_config("builddir") or "build", "$(plat)/$(arch)/$(mode)"))
-- A separate SDK build directory: never reconfigure the running BDS project.
add_rules("mode.debug", "mode.release")
includes("../../build-support/game-line.lua")
includes("../../build-support/dev-tools.lua")
includes("../../build-support/structure-sdk.lua")
shanhai_game_line_defines()
if has_config("dev_tools") then
    add_defines("SHANHAI_DEV_TOOLS")
end
includes("../../src/kernel")
add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")
add_requires("levilamina " .. shanhai_levilamina_version(),
    {configs = {target_type = "client"}})
if get_config("game_line") == "26.51" then
    -- Match the 26.51.9 SDK/runtime used by this game target. The package
    -- repository later changed this transitive header dependency to 2.0.0.
    -- Pin the verified container layout instead of mixing it with the SDK.
    add_requireconfs("levilamina.parallel-hashmap", {override = true, version = "v1.3.12"})
end
add_requires("levibuildscript")
set_runtimes("MD")
set_languages("c++20")
set_toolchains("clang-cl")

target("karma-worldgen-client")
    on_load(shanhai_structure_sdk_overlay)
    add_deps("terrain-kernel")
    set_default(false)
    set_kind("shared")
    set_symbols("debug")
    add_rules("@levibuildscript/linkrule")
    add_packages("levilamina")
    add_defines("KARMA_CLIENT", "NOMINMAX", "UNICODE")
    add_cxflags("/EHa", "/utf-8", "/fp:precise", "/clang:-ffp-contract=off", "-Wno-invalid-offsetof")
    add_includedirs("../../src")
    add_files("client.cpp", "../../src/Worldgen.cpp", "../../experiments/vanilla-structure-runtime/lab.cpp", "../../src/MemoryOperators.cpp")
    add_syslinks("bcrypt")
target_end()

target("karma-client-sdk-check")
    set_kind("shared")
    add_rules("@levibuildscript/linkrule")
    add_packages("levilamina")
    add_defines("NOMINMAX", "UNICODE")
    add_cxflags("/EHsc", "/utf-8")
    add_files("sdk_check.cpp")
target_end()

-- Deliberately not a distributable mod. Compile the existing implementation
-- against client headers to expose actual ABI/API differences before porting.
target("karma-client-legacy-check")
    add_deps("terrain-kernel")
    set_default(false)
    set_kind("shared")
    add_rules("@levibuildscript/linkrule")
    add_packages("levilamina")
    add_defines("NOMINMAX", "UNICODE")
    add_cxflags("/EHsc", "/utf-8", "/fp:precise", "/clang:-ffp-contract=off", "/arch:AVX2")
    add_includedirs("../../src")
    add_files("../../src/Worldgen.cpp")
    add_files("../../src/MemoryOperators.cpp")
    add_syslinks("bcrypt")
target_end()

target("karma-client-structures-check")
    on_load(shanhai_structure_sdk_overlay)
    add_deps("terrain-kernel")
    set_default(false)
    set_kind("shared")
    add_rules("@levibuildscript/linkrule")
    add_packages("levilamina")
    add_defines("NOMINMAX", "UNICODE")
    add_cxflags("/EHa", "/utf-8", "/arch:AVX2", "/clang:-ffp-contract=off", "-Wno-invalid-offsetof")
    add_includedirs("../../src")
    add_files("../../experiments/vanilla-structure-runtime/lab.cpp", "../../src/MemoryOperators.cpp")
target_end()

-- SDK-backed seed accessor regression; runs without loading Minecraft or a mod.
target("bedrock-seed-test")
    set_kind("binary")
    set_default(false)
    add_packages("levilamina")
    add_undefines("NDEBUG")
    add_defines("NOMINMAX", "UNICODE")
    add_cxflags("/EHsc", "/utf-8")
    add_includedirs("../../src")
    add_files("../../tests/bedrock_seed.cpp")
target_end()
