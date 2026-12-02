-- Dynamic screen test: an animated pattern on a node, a focus view that
-- echoes keys to chat, and a stripe that changes colour on every key press.
--
-- For a smooth 32 fps picture set `dedicated_server_step = 0.03`.

-- Created at load time, so the id can go into the node tiles
local SCREEN_ID = assert(core.screen_create())
local W, H = 256, 160
local BAR_H = 16
local FPS = 32

-- The 16 VGA text mode colours
local palette = {
	"#000000", "#0000AA", "#00AA00", "#00AAAA",
	"#AA0000", "#AA00AA", "#AA5500", "#AAAAAA",
	"#555555", "#5555FF", "#55FF55", "#55FFFF",
	"#FF5555", "#FF55FF", "#FFFF55", "#FFFFFF",
}

local texture = ("[display:%d:%dx%d"):format(SCREEN_ID, W, H)

core.register_node("testscreen:screen", {
	description = "Screen Test Node\n" ..
		"Shows an animated dynamic screen.\n" ..
		"Rightclick: open the focus view (Ctrl+Alt releases it)",
	tiles = {
		"testnodes_node.png", "testnodes_node.png",
		"testnodes_node.png", "testnodes_node.png",
		"testnodes_node.png", texture,
	},
	paramtype2 = "4dir",
	groups = {dig_immediate = 3},
	on_rightclick = function(pos, node, clicker)
		if clicker and clicker:is_player() then
			core.screen_focus(clicker:get_player_name(), SCREEN_ID, true)
		end
	end,
})

-- Diagonal stripes: one long row, and each screen row is a window into it
local PERIOD = 32
local stripe_row
do
	local t = {}
	for x = 0, W + PERIOD - 1 do
		t[#t + 1] = string.char(1 + math.floor(x / 4) % 14)
	end
	stripe_row = table.concat(t)
end

local bar_color = 15
local frame = 0
local acc = 0

local function render()
	local rows = {}
	for y = 0, H - BAR_H - 1 do
		local off = (y + frame) % PERIOD
		rows[#rows + 1] = stripe_row:sub(off + 1, off + W)
	end
	local bar = string.rep(string.char(bar_color), W * BAR_H)

	return {
		width = W,
		height = H,
		format = "indexed",
		palette = palette,
		rects = {
			{x = 0, y = 0, w = W, h = H - BAR_H, data = table.concat(rows)},
			{x = 0, y = H - BAR_H, w = W, h = BAR_H, data = bar},
		},
	}
end

core.register_globalstep(function(dtime)
	acc = acc + dtime
	if acc < 1 / FPS then
		return
	end
	acc = 0
	frame = frame + 1
	core.screen_update(nil, SCREEN_ID, render())
end)

-- Late joiners need a picture too; the next frame covers that.

core.register_on_screen_input(function(player, id, events)
	if id ~= SCREEN_ID then
		return false
	end

	local name = player:get_player_name()
	for _, ev in ipairs(events) do
		if ev.type == "key" and ev.pressed then
			bar_color = 1 + ev.scancode % 15
			core.chat_send_player(name, ("[testscreen] key %d%s"):format(
				ev.scancode, ev.char and (" '" .. ev.char .. "'") or ""))
		elseif ev.type == "text" then
			core.chat_send_player(name, "[testscreen] text: " .. ev.text)
		elseif ev.type == "closed" then
			core.chat_send_player(name, "[testscreen] focus view closed")
		end
	end
	return true
end)

core.register_chatcommand("screenfocus", {
	params = "[on|off]",
	description = "Open or close the focus view of the test screen",
	func = function(name, param)
		local open = param ~= "off"
		if not core.screen_focus(name, SCREEN_ID, open) then
			return false, "Your client does not support screens."
		end
		return true
	end,
})

-- Hand out the test node on every join, so existing worlds get it too
core.register_on_joinplayer(function(player)
	local inv = player:get_inventory()

	if inv:contains_item("main", "testscreen:screen") then
		return
	end
	inv:add_item("main", "testscreen:screen")
end)
