-- Drop-in Karta session save/restore bindings and login prompt hook.
-- Copy to ~/.config/hypr/lua/karta-session.lua and load from ~/.config/hypr/hyprland.lua:
--   dofile(os.getenv("HOME") .. "/.config/hypr/lua/karta-session.lua")

local karta_session = os.getenv("HOME") .. "/.local/bin/karta-session"

-- Prompt shortly after login (gives hyprpm reload + notification daemon time to start).
hl.on("hyprland.start", function()
    hl.exec_cmd("sh -c 'sleep 3 && " .. karta_session .. " prompt --ui auto'")
end)

-- Manual save / restore / interactive popup keybindings.
hl.bind("SUPER + CTRL + S", function()
    hl.exec_cmd(karta_session .. " save --notify")
end)

hl.bind("SUPER + CTRL + R", function()
    hl.exec_cmd(karta_session .. " restore")
end)

hl.bind("SUPER + CTRL + SHIFT + R", function()
    hl.exec_cmd(karta_session .. " prompt --ui rofi --force")
end)
