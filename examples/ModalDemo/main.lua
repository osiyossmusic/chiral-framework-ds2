-- Modal Demo: a small menu that keeps the game's hands off the controls while it is open.
-- L1 + D-pad left on any pad, or Left Ctrl + O, opens it. D-pad, arrows or the mouse wheel choose; Cross/A or Space accept; Circle/B or Backspace close.
-- It shows: block_all, hidden buttons, the wheel, events, moving Sam, and what the game shares online (read only).
-- SPDX-License-Identifier: MIT

local items = { "Remember this spot", "Take me back there", "What is around?", "Close" }
local open, sel, spot = false, 1, nil
local shown = 0                         -- when the menu was last drawn

local function draw()
  shown = chiral.time()
  local lines = {}
  for i, name in ipairs(items) do lines[i] = i == sel and "> " .. name .. " <" or name end
  chiral.text(1, table.concat(lines, "\n"), { corner = "top_left" })   -- a text that stays, until close()
end

local function close(text, seconds)
  open = false
  chiral.text(1)                        -- without a text, it goes away
  chiral.block_all(false)               -- what is still pressed does not reach the game until it is let go
  chiral.notify(text or "Menu closed.", seconds or 2)
end

local function accept()
  if sel == 1 then
    local x, y, z = chiral.sam_position()
    if x then spot = { x, y, z } end
    close(x and "Remembered." or "Sam is not here now.")
  elseif sel == 2 then
    if not spot then return chiral.notify("Remember a spot first.", 2) end
    close("Going back...")
    chiral.timer(500, 0, function()     -- with the menu closed Sam can be moved again
      local ok, why = chiral.sam_teleport(spot[1], spot[2], spot[3], nil, false, true)   -- the last one: on the ground
      chiral.notify(ok and "Here you are." or "Not now: " .. why .. ".", 3)
    end)
  elseif sel == 3 then                  -- read only: Chiral sends nothing online
    local list, n = chiral.structures(300, "other_player")
    if not list then return close("The map is not ready.") end
    local near = list[1] and (" Nearest: " .. list[1].kind .. ", " .. math.floor(list[1].distance or 0) .. " m.") or ""
    close((chiral.online() and "Online. " or "Not online. ") .. n .. " structures of other players within 300 m." .. near, 8)
  else
    close()
  end
end

chiral.on("online", function(on) chiral.log("online: " .. tostring(on)) end)
chiral.on("structure", function(s) chiral.log("another player's " .. s.kind .. " appeared, " .. math.floor(s.distance or -1) .. " m away") end)

local function move(n) sel = (sel - 1 + n) % #items + 1; draw() end

-- the last argument: the game does not see D-pad left while L1 is held
chiral.bind("open", "pad L1+DpadLeft, key LeftCtrl+O", function()
  if open then return end
  if not chiral.block_all(true) then return chiral.notify("The controls cannot be held right now.", 3) end
  open, sel = true, 1
  draw()
end, "playing", "DpadLeft")

local pad = { DpadUp = -1, DpadLeft = -1, DpadDown = 1, DpadRight = 1 }
local key = { Up = -1, Left = -1, Down = 1, Right = 1 }
local function input(kind, name, down)
  if not open then return end
  if kind == "wheel" then return move(name > 0 and -1 or 1) end
  if not down then return end
  local n = kind == "button" and pad[name] or kind == "key" and key[name]
  if n then move(n)
  elseif name == "Cross" or name == "Space" then accept()
  elseif name == "Circle" or name == "Backspace" then close() end
end
chiral.on_input(input, "all")           -- buttons and keys
chiral.on_input(input, "wheel")

-- The player can always take the controls back (Options + Create or Esc for 3 seconds): notice it and close.
chiral.on_frame(function()
  if not open then return end
  if not chiral.blocked() then close("Menu closed by the player.")
  elseif chiral.time() - shown > 5 then draw() end          -- while it is open it is always on the screen
end)

chiral.on("sam_teleported", function(x0, y0, z0, x, y, z, by) chiral.log(string.format("Sam moved to %.1f %.1f %.1f by %s", x, y, z, by or "the game")) end)
