-- Game ABI and mod content versions are independent. Build one DLL per ABI.
option("game_line")
    set_default("26.51")
    set_showmenu(true)
    set_values("26.20", "26.51", "26.60")
option_end()

-- LeviLamina SDK pinned to each game line. 26.60.6 ships client data
-- v26.60.5-client.13 for Minecraft for Windows 1.26.60.5.
function shanhai_levilamina_version()
    local line = get_config("game_line")
    if line == "26.20" then
        return "26.20.7"
    elseif line == "26.60" then
        return "26.60.6"
    end
    return "26.51.9"
end

-- Root-scope defines in an included file only reach that file's targets, so
-- each project file calls this helper. SHANHAI_MC_26_51 means "26.51 or newer";
-- SHANHAI_MC_26_60 marks code that differs from 26.51.
function shanhai_game_line_defines()
    local line = get_config("game_line")
    if line ~= "26.20" then
        add_defines("SHANHAI_MC_26_51")
    end
    if line == "26.60" then
        -- The 26.60 SDK names locals `small`; full <Windows.h> pulls in
        -- rpcndr.h, which defines `small` as a macro. LeviLamina itself
        -- builds with the lean Windows headers.
        add_defines("SHANHAI_MC_26_60", "WIN32_LEAN_AND_MEAN")
    end
end
