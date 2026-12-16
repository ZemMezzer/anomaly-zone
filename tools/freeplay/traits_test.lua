-- Run from the repository root with Lua 5.1.
local path="xrRazom/gamedata/"
local rules,section={}
for line in io.lines(path.."configs/plugins/zone_traits.ltx") do
    local id=line:match("^%[([%w_]+)%]")
    if id then section={} rules[id]=section end
    local k,v=line:match("^([%w_]+) = (.+)")
    if k then section[k]=v end
end
function ini_file() return {r_string=function(_,s,k) return assert(rules[s][k]) end} end
local events,cb,state={},{},{}
local client,wire,now,delta=false,nil,0,0
local actor={id=function() return 1 end,alive=function() return true end,
    GetSatiety=function() return 0.5 end,V_Satiety=function() return .001 end,
    change_satiety=function(_,x) delta=delta+x end}
actor.cast_Actor=function() return actor end
actor.conditions=actor.cast_Actor
db={actor=actor}
function RegisterScriptCallback(k,f) cb[k]=f end
function XrrIsHost() return not client end
function XrrIsConnected() return client end
function XrrPlayers() return {PeerNickByNetid=function(_,id) return "peer"..id end} end
alife_storage_manager={get_state=function() return state end}
xrr_script_event={register=function(k,f) events[k]=f end,send=function(k,target,msg) wire={k,target,msg} end}
hit={telepatic=1,chemical_burn=2,radiation=3,burn=4,light_burn=5,shock=6}
GameLoaded=true
game={get_game_time=function() return {t=now,diffSec=function(self,x) return self.t-x.t end} end}
function time_global() return now*1000 end
dofile(path.."scripts/zone_traits.script")
start()
assert(valid("") and valid("hunger_resist") and not valid("junk"))
assert(not valid("psi_weak,psi_resist") and not valid("hunger_weak,hunger_weak"))
assert(evaluate("").points==4 and evaluate("").limit==6)
assert(valid("psi_resist,hunger_resist") and evaluate("psi_resist,hunger_resist").points==0)
assert(not valid("psi_resist,hunger_resist,heat_resist"))
for _,axis in ipairs({"chemical","radiation"}) do
    assert(evaluate(axis.."_resist").points==3 and evaluate(axis.."_weak").points==5)
    assert(evaluate(axis.."_resist").scale[axis]==0.95 and evaluate(axis.."_weak").scale[axis]==1.05)
end
assert(evaluate("chemical_resist,radiation_resist,psi_resist").points==0)
local legacy="psi_resist,heat_resist,electric_resist,chemical_weak"
assert(not valid(legacy))
enter(legacy)
assert(active()=="")
local full="psi_weak,chemical_weak,radiation_weak,heat_weak,hunger_weak,electric_weak"
assert(valid(full) and evaluate(full).count==6)
assert(valid("psi_weak,chemical_weak,radiation_resist,heat_resist,hunger_resist,electric_resist"))
assert(evaluate(toggle(full,"psi_resist")).count==6)
assert(evaluate(toggle(full,"psi_weak")).count==5)
assert(not valid(",") and not valid("psi_weak,"))
assert(toggle("psi_weak","psi_resist")=="psi_resist")
for _,r in ipairs(choices()) do
    local code=r.id
    if r.points<0 then code=code..","..(r.axis=="hunger" and "psi_weak" or "hunger_weak") end
    assert(valid(code))
    enter(code)
    enter(code)
    for i,axis in ipairs({"psi","chemical","radiation","heat","heat","electric","other"}) do
        local h={power=1,type=i}
        cb.on_before_hit_after_calcs(h,{id=function() return 2 end})
        assert(h.power==1)
        cb.on_before_hit_after_calcs(h,actor)
        assert(h.power==(evaluate(code).scale[axis] or 1))
    end
end
enter("hunger_weak")
cb.actor_on_update()
now=10
cb.actor_on_update()
assert(math.abs(delta+.002)<1e-8)
actor.SetTraitHungerRate=function(_,v) actor.rate=v end
enter("hunger_resist,psi_weak")
assert(actor.rate==0.8)
now=20
cb.actor_on_update()
assert(math.abs(delta+.002)<1e-8)
client=true
enter("psi_resist,hunger_weak")
cb.actor_on_update()
assert(wire[2]=="host" and actor.rate==1)
local request=wire
client=false
events[wire[1]]("1psi_resist,hunger_resist,heat_resist","42")
assert(wire==request)
events[wire[1]](wire[3],"42")
assert(wire[2]=="42")
assert(wire[3]==request[3])
client=true
events[wire[1]](wire[3],"43")
assert(active()=="")
events[wire[1]](wire[3],"host")
assert(active()=="psi_resist,hunger_weak" and actor.rate==1.2)
client=false
local previous=wire
events[request[1]]("1"..legacy,"99")
assert(wire==previous)
events[request[1]]("1","42")
assert(wire[3]=="1")
assert(#choices()==23)
assert(evaluate("fragile").points==9 and not valid("fragile,steadfast"))
assert(toggle("steadfast","fragile")=="fragile")
enter("steadfast")
assert(steadfast() and drop_chance(.9)==0 and not monster_drop(true))
enter("")
assert(monster_drop(true) and not monster_drop(false))
assert(drop_chance(.2)==0 and drop_chance(.25)==.1)
enter("fragile")
assert(not steadfast() and drop_chance(.15)==0 and drop_chance(.25)==.2)
assert(drop_chance(.75)==.5 and math.abs(drop_chance(.20)-.16)<1e-6)
local mock={id=function() return 77 end}
local owner={drop_item=function() end}
cb.actor_on_item_drop(mock)
assert(drop_chance(.5)==.4)
impact_drop(owner,mock)
now=now+1
assert(drop_chance(.5)==.4)
impact_drop(owner,mock)
cb.actor_on_item_drop(mock)
now=now+14.99
assert(drop_chance(.5)==0 and monster_drop(false) and monster_drop(true))
now=now+.02
assert(drop_chance(.5)==.4)
assert(not valid("frugal,wasteful") and toggle("frugal","wasteful")=="wasteful")
assert(evaluate("frugal").points==2 and evaluate("wasteful").points==5)
enter("frugal")
assert(battery_drain(100)==90 and battery_drain(-100)==-100)
enter("wasteful")
assert(battery_drain(100)==105 and battery_drain(0)==0)
enter("")
assert(battery_drain(100)==100)
assert(not valid("athlete,smoker") and not valid("vigorous,frail"))
assert(valid("armor_expert,weapon_expert"))
for _,id in ipairs({"armor_expert","weapon_expert"}) do
    assert(not valid(id..",generalist"))
    assert(toggle("generalist",id)==id)
end
assert(toggle("armor_expert,weapon_expert","generalist")=="generalist")
actor.SetTraitVitals=function(_,hp,cost) actor.pool,actor.cost=hp,cost end
actor.SetTraitWear=function(_,gear,weapon) actor.gear,actor.weapon=gear,weapon end
function IsWeapon(o) return o=="weapon" end
function IsOutfit(o) return o=="armor" end
function IsHeadgear(o) return o=="helmet" end
function IsItem(k,_,o) return k==o end
function clamp(v,a,b) return math.min(b,math.max(a,v)) end
enter("steadfast")
assert(steadfast() and evaluate(active()).points==1)
enter("athlete,vigorous,chemical_weak,radiation_weak")
assert(not steadfast() and actor.pool==1.15 and actor.cost==.75)
enter("frail,smoker")
assert(actor.pool==.9 and actor.cost==1.15)
enter("armor_expert,weapon_expert")
assert(actor.pool==1 and actor.cost==1 and actor.gear==.9 and actor.weapon==.9)
for _,item in ipairs({"armor","helmet","backpack","weapon"}) do
    assert(repair_target(item,50,20)==71 and repair_target(item,90,20)==100)
end
enter("generalist")
assert(actor.gear==.95 and actor.weapon==.95)
for _,item in ipairs({"weapon","armor","helmet","backpack","other"}) do
    assert(repair_target(item,50,20)==70.4 and repair_target(item,90,20)==100)
end
enter("")
assert(actor.gear==1 and actor.weapon==1)
cb.actor_on_net_destroy()
assert(active()=="")
print("Traits: validation, modifiers and host approval passed")
