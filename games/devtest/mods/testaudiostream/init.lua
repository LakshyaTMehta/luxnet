-- /audiotone [hz]: plays a tone where you stand, heard within 16 nodes
-- /audiotone off: stops it

local RATE = 48000
local RANGE = 16

local tone -- {id, pos, freq, phase, start, sent}

local function stop()
	if tone then
		core.audio_stream_remove(tone.id)
		tone = nil
	end
end

local function listeners(pos)
	local names = {}
	for _, player in ipairs(core.get_connected_players()) do
		if vector.distance(player:get_pos(), pos) <= RANGE then
			names[#names + 1] = player:get_player_name()
		end
	end
	return names
end

core.register_globalstep(function()
	if not tone then
		return
	end
	-- As many samples as real time asks for, so the stream keeps pace
	local due = math.floor((core.get_us_time() - tone.start) * RATE / 1e6)
	local n = due - tone.sent
	if n <= 0 then
		return
	end
	local bytes = {}
	local step = 2 * math.pi * tone.freq / RATE
	for i = 1, n do
		local v = math.floor(12000 * math.sin(tone.phase) + 0.5) % 65536
		bytes[i] = string.char(v % 256, math.floor(v / 256))
		tone.phase = (tone.phase + step) % (2 * math.pi)
	end
	tone.sent = due
	core.audio_stream_push(listeners(tone.pos), tone.id, table.concat(bytes))
end)

core.register_chatcommand("audiotone", {
	params = "[<hz> | off]",
	description = "Play a test tone from an audio stream where you stand",
	func = function(name, param)
		if not core.has_feature("audio_streams") then
			return false, "This engine was built without audio streams"
		end
		stop()
		if param == "off" then
			return true, "Tone stopped"
		end
		local player = core.get_player_by_name(name)
		local freq = tonumber(param) or 440
		local pos = vector.round(player:get_pos())
		local id = core.audio_stream_create({pos = pos, rate = RATE})
		if not id then
			return false, "Could not create an audio stream"
		end
		tone = {id = id, pos = pos, freq = freq, phase = 0,
			start = core.get_us_time(), sent = 0}
		return true, ("Playing %d Hz at %s; walk away to hear it fade"):format(
			freq, core.pos_to_string(pos))
	end,
})
