-- Diagnostic and test entry points are opt-in for local development builds.
option("dev_tools")
    set_default(false)
    set_showmenu(true)
    set_description("Include local development tests and diagnostics")
option_end()
-- Root-scope settings in an included file apply only to that file's targets.
-- Each project file therefore adds SHANHAI_DEV_TOOLS beside SHANHAI_MC_26_51.
