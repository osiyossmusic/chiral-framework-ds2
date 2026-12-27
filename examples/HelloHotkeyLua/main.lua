-- Hello Hotkey (Lua): L1 + D-pad up on any pad, or Left Ctrl + L, shows what is going on in the game.
-- Copy this folder to <game>\Chiral\Mods\HelloHotkeyLua. With DevMode = on in Chiral.ini, save this file and it reloads by itself.
-- SPDX-License-Identifier: MIT

local seconds = chiral.config_get("seconds", 3)   -- the player can change it in config.ini

local function what()
  if chiral.state("ring_terminal") then return "you are in the ring terminal" end
  if chiral.state("paused")        then return "the game is paused" end
  if chiral.state("weapon_wheel")  then return "the weapon wheel is open" end
  if chiral.state("cutscene")      then return "a cutscene is playing" end
  if chiral.state("mounted")       then return "you are riding something" end
  if chiral.state("playing")       then return "you are playing" end
  return "you are in some menu"
end

chiral.bind("hello", "pad L1+DpadUp, key LeftCtrl+L", function(device)
  local w = what()
  chiral.notify("Hello from Lua! Right now " .. w .. ".", seconds)
  chiral.timer(4000, 0, function()
    chiral.notify("And this came from a timer, 4 seconds later.", 3)
  end)
  chiral.log(w .. " (" .. device .. ")")
end, "always")

-- Other mods can talk to this one: Companion Demo says when she arrives.
chiral.on_message("companion-demo.arrived", function(from, topic, x, y, z)
  chiral.log(string.format("%s says that she arrived at %.0f, %.0f, %.0f", from, x or 0, y or 0, z or 0))
end)
