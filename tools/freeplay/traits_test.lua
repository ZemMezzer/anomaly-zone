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
assert(active()==legacy)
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
events[request[1]]("1","42")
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
state.zone_peer_traits.peer42=legacy
events[request[1]]("1","42")
assert(wire[3]=="1"..legacy)
client=true
enter(legacy)
events[wire[1]](wire[3],"host")
assert(active()==legacy)
cb.actor_on_net_destroy()
assert(active()=="")
print("Traits: validation, all effects, host approval and reconnect passed")
