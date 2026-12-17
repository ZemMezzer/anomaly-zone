-- Run with LuaJIT from the repository root.
dofile(arg[1] or "xrRazom/gamedata/scripts/zone_death.script")
local a,objects,world,events={},{},{},{}
local now,spot=1000,false
db={actor=a}
GameLoaded=true
function XrrIsConnected() return false end
function time_global() return now end
function RegisterScriptCallback(name,f) events[name]=f end
xrr_script_event={register=function() end}
ini_sys={r_bool_ex=function(_,s) return s=="quest" end}
alife_storage_manager={get_state=function() return {zone_freeplay_world=world} end}
level={
    object_by_id=function(id) return objects[id] end,
    map_add_object_spot_ser=function(id,kind,hint)
        assert(id==10 and kind=="treasure" and hint=="ui_zone_death_site")
        spot=true
    end,
    map_remove_object_spot=function() spot=false end
}
local sim={}
function alife() return sim end
function sim:object(id) return objects[id] end
function sim:create(section)
    assert(not objects[10])
    local box={id=function() return 10 end,section=function() return section end,loot={}}
    box.section_name=box.section
    function box:is_inv_box_empty() return next(self.loot)==nil end
    objects[10]=box
    return {id=10}
end
function sim:release(box) objects[box:id()]=nil end
function a:id() return 0 end
function a:position() return 0 end
a.level_vertex_id=a.position
a.game_vertex_id=a.position
function a:item_in_slot(i) if i==13 then return objects[1] elseif i==8 then return objects[6] end end
function a:is_on_belt(o) return o==objects[2] end
function a:iterate_inventory(f) for i=1,6 do f(nil,objects[i]) end end
function a:money() return self.cash end
function a:give_money(v) self.cash=self.cash+v end
function a:transfer_item(o,box)
    assert(o.owner==self)
    o.owner=box
    box.loot[o:id()]=o
end
start()
local function tick(ms)
    now=now+ms
    events.actor_on_update()
end
for _,fee in ipairs({0,5,10,20,50,75,100}) do
    for mode,expected in pairs({[0]="",gear="12",pack="3",all="123"}) do
        a.cash=101
        for i,s in ipairs({"backpack","belt","device_pda_1","quest","internal","device_pda_1"}) do
            objects[i]={owner=a,id=function() return i end,section=function() return s end,
                parent=function(o) return o.owner end}
        end
        local _,charged=begin(rules(fee,mode),function(o) return o:section()~="internal" end)
        assert(charged==math.floor(101*fee/100) and a.cash==101-charged)
        assert(transferring(now)==(mode~=0))
        assert(not transferring(now))
        tick(300)
        local box=objects[10]
        assert(spot==(mode~=0) and (box~=nil)==spot)
        for i=1,6 do
            assert(objects[i].owner==(expected:find(tostring(i)) and box or a))
        end
        if box then
            for i=1,3 do
                box.loot[i]=nil
                tick(300)
                if next(box.loot) then assert(spot) end
            end
            tick(800)
            assert(not spot and not objects[10] and not next(world.death_bags))
        end
    end
end
assert(rules(80,"invalid").money==0 and rules(nil,nil).items==0)
print("Death penalties: 28 combinations passed")

game={}
dofile(arg[2] or "xrRazom/gamedata/scripts/zone_profiles.script")
function ini_sys:section_exist() return true end
function ini_sys:r_string_ex(section) return section.."_portrait" end
db.actor_binder={character_icon="exo_portrait"}
local suit={section=function() return "exo" end}
function a:item_in_slot(i) if i==7 then return suit end end
function a:set_character_icon(icon) self.icon=icon end
refresh_portrait()
assert(a.icon=="exo_portrait")
suit=nil
refresh_portrait()
assert(a.icon=="ui_inGame2_no_data" and db.actor_binder.character_icon==a.icon)
assert(portrait({portrait="exo_portrait",items={{sec="exo"}}})==a.icon)
assert(portrait({items={{slot=7,sec="jacket"}}})=="jacket_portrait")
print("Outfit and fallback portraits passed")
