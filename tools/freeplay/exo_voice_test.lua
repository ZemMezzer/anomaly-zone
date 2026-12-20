-- Run from the repository root with Lua 5.1 or LuaJIT.
local cb, now, fields, active = {}, 0, {}, nil
local suit, surge, busy, travel, dead
GameLoaded = true
level = {}
CActorCondition = {infl_rad=1, infl_acid=2, infl_psi=3, infl_fire=4}
hit = {chemical_burn=11, light_burn=10, burn=0}
local actor = {
    id=function() return 0 end,
    bleeding=0, alive=function() return not dead end,
    item_in_slot=function(_, n) assert(n==7) return suit end,
    cast_Actor=function(self) return self end,
    conditions=function(self) return self end,
    GetZoneDanger=function(_, index) return fields[assert(index)] or 0 end,
}
db = {actor=actor}
ini_sys = {r_string_ex=function(_, section, key)
    if section == "exo_fw_psi" and key == "voice_psi" then return "off" end
    if section == "exo_fw_psi" or section == "exo_fw_vivian_en" then
        return ({voice_bank="vivian_en",hud_dose="on",hud_psi=section=="exo_fw_psi" and "Psy_" or "RF_"})[key]
    end
    if key=="repair_type" then
        if section=="exo_outfit" or section=="stalker_proto_exo_outfit" then return "outfit_exo" end
        return "outfit_light"
    end
    assert(key=="exo_firmware")
    if section=="psi_outfit" then return "psi" end
    if section=="exo_outfit" then return "vivian_en" end
end}
ini_sys.section_exist=function(_,s) return s=="exo_fw_psi" or s=="exo_fw_vivian_en" end
actor_status={prepare_indictors_list=function() end, indicators={Radiation={},RadiationRestore={typ="booster"}},get_radiation=function(v) assert(v) return 3 end}
local surgePower
level.set_exo_surge_indicator=function(p) surgePower=p end
function time_global() return now end
function RegisterScriptCallback(name, fn) cb[name]=fn end
zone_profiles = {busy=function() return busy end}
zone_freeplay = {relocating=function() return travel end}
surge_manager = {CSurgeManager={}, is_started=function() return surge end}
local running, starts, motor = false, 0, nil
function IsMoveState(state) assert(state=="mcSprint") return running end
local played, chimeActive, chimeStarted
sound_object = setmetatable({s2d=5}, {__call=function(_,path)
    if path=="interface\\exo\\servo" then
        return {
            play=function(self,target,delay,mode)
                assert(target==actor and delay==0 and mode==sound_object.s2d)
                starts, motor, self.volume = starts+1, self, 1
            end,
            playing=function(self) return motor==self end,
            stop=function() motor=nil end,
        }
    end
    if path=="interface\\exo\\chime" then
        return {
            length=function() return 340 end,
            play=function(self,target,delay,mode)
                assert(target==actor and delay==0 and mode==sound_object.s2d)
                assert(not active and not chimeActive and not chimeStarted)
                self.volume=1
                chimeActive, chimeStarted=self,true
            end,
            playing=function(self) return chimeActive==self end,
            stop=function() chimeActive=nil end,
        }
    end
    local name=assert(path:match("^interface\\exo\\vivian_en\\(%w[%w_]*)$"))
    return {
        play=function(self, target, delay, mode)
            local expected=({bleeding=515,systems_online=405})[name] or 454
            assert(target==actor and delay==expected/1000 and mode==sound_object.s2d)
            assert(chimeActive and chimeStarted)
            assert(not active and not played, "overlapping playback")
            self.volume=.5 -- existing sound hook attenuation
            active, played = self, name
        end,
        playing=function(self) return active==self end,
        stop=function(self) if active==self then active=nil end end,
    }
end})
local function equip(id, section)
    suit=id and {id=function() return id end, section=function() return section or "exo_outfit" end}
end
local function tick(want, ms)
    now, played, chimeStarted = now+(ms or 100), nil, nil
    cb.actor_on_update()
    assert(not chimeStarted or played)
    if played then
        assert(chimeActive.volume==.85 and active.volume==.425)
    end
    assert(played==want, ("at %d expected %s, got %s"):format(now,tostring(want),tostring(played)))
end
local function finish(want)
    active,chimeActive=nil,nil
    tick()
    tick(want,500)
end

dofile(arg and arg[1] or "client/gamedata/scripts/exo_voice.script")
on_game_start()
fields[1]=.5
tick()
equip(1,"plain") tick()
fields={}
equip(2) tick("systems_online")
tick()
fields={.2,.8,.4,.35}
tick("chemicals")
finish()
fields[2]=0
tick("psi") -- now dominant after chemical exposure ends
finish()
fields={}
tick()
tick(nil,89100)
fields[2]=.6
tick() -- 89.9 seconds outside
fields={}
tick()
fields[2]=.6
tick("chemicals",90000)
finish()
for _,entry in ipairs({{1,"radiation"},{3,"psi"},{4,"heat"}}) do
    fields={} tick()
    fields[entry[1]]=.3
    tick(entry[2],90100)
    tick()
    finish()
end
actor.bleeding=.003
tick("bleeding")
surge=true
tick("emission")
finish()
tick(nil,40000)
actor.bleeding=0
tick()
actor.bleeding=.001
tick()
tick(nil,90000)
actor.bleeding=0
tick()
actor.bleeding=.001
tick("bleeding")
finish()
surge=false
tick()
surge=true
tick("emission")
actor.bleeding=0 tick()
actor.bleeding=.01 tick()
actor.bleeding=0 tick()
finish() -- bleeding cleared before the long alert finished
equip(nil) tick()
equip(8) tick("systems_online")
equip(nil) tick()
assert(not active and not chimeActive)
surge=false fields={}
busy=true equip(9) tick()
busy=false tick()
travel=true tick()
travel=false equip(10) tick()
dead=true tick()
dead=false tick()
cb.actor_on_net_destroy()
equip(11) tick()
equip(12) tick("systems_online")
cb.actor_on_net_destroy()
assert(not active)
-- A weak field at Jupiter applies real damage even with a zero HUD reading.
fields={}
local function acid(target,power)
    cb.on_before_hit_after_calcs({type=hit.chemical_burn,power=power},target)
end
tick()
acid({id=function() return 99 end},.0023)
acid(actor,0)
tick()
acid(actor,.0023)
tick("chemicals")
finish()
for i=1,240 do
    acid(actor,.0023)
    tick(nil,400)
end
tick(nil,1100)
acid(actor,.0023)
tick(nil,89000)
tick(nil,1100)
tick(nil,90000)
acid(actor,.0023)
tick("chemicals")
cb.actor_on_net_destroy()
for _,kind in ipairs({hit.light_burn,hit.burn}) do
    local function thermal(target,power)
        cb.on_before_hit_after_calcs({type=kind,power=power},target)
    end
    fields={}
    tick()
    thermal({id=function() return 99 end},.01)
    thermal(actor,0)
    tick()
    thermal(actor,.001)
    tick("heat")
    finish()
    fields[4]=.06
    tick()
    fields[4]=0
    for i=1,240 do
        thermal(actor,.001)
        tick(nil,400)
    end
    tick(nil,1100)
    tick(nil,89000)
    thermal(actor,.001)
    tick()
    tick(nil,1100)
    tick(nil,90000)
    thermal(actor,.001)
    tick("heat")
    cb.actor_on_net_destroy()
end
tick()
-- The ambient sensor sees through all protection. Ignore post-hit signals.
cb={}
local ambient={}
level.get_ambient_zone_power=function(index) return ambient[index] or 0 end
on_game_start()
assert(not cb.on_before_hit_after_calcs)
actor.GetZoneDanger=function() error("protected HUD reading used") end
for index,cue in ipairs({"radiation","chemicals","psi","heat"}) do
    cb.actor_on_net_destroy()
    ambient={}
    tick()
    ambient[index]=.001
    tick(cue)
    finish()
    ambient[index]=1
    tick(nil,95000)
    ambient[index]=0
    tick()
    ambient[index]=.01
    tick(nil,89900)
    ambient[index]=0
    tick()
    ambient[index]=.01
    tick(cue,90000)
end
cb.actor_on_net_destroy()
assert(not active and not chimeActive)
local storm=surge_manager.CSurgeManager
equip(nil)
storm:displayIndicators(1)
assert(surgePower==1 and dose_indicator()==0)
assert(actor_status.indicators.RadiationRestore.typ=="booster")
equip(90)
storm:displayIndicators(1)
assert(surgePower==1 and dose_indicator()==3)
equip(91,"psi_outfit")
storm:displayIndicators(1)
storm:displayIndicators(0)
assert(surgePower==0)
ambient={[3]=1,[1]=.4}
tick("radiation")
cb.actor_on_net_destroy()
equip(92,"plain")
storm:displayIndicators(1)
assert(surgePower==1 and dose_indicator()==0)
ambient={}
tick()
running=true tick()
assert(starts==0)
equip(93,"stalker_proto_exo_outfit") tick()
assert(starts==0 and dose_indicator()==0)
running=false tick()
running=true tick(nil,400)
tick() tick()
assert(starts==1 and motor)
running=false tick()
running=true tick()
assert(starts==1)
running=false tick()
equip(94) tick("systems_online")
running=true tick()
assert(starts==2 and motor and active and chimeActive)
cb.actor_on_net_destroy()
assert(not motor)
tick()
assert(starts==2)
print("exo_voice OK")
