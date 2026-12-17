local prev=on_game_start
function on_game_start()
 prev()
 local at,stage,deadline=0,0,nil
 local items={}
 local mine,theirs,waiting,photo

 local guest=string.find(getFS():update_path("$app_data_root$",""):lower(),"peer",1,true)
 local function log(s)
    printf("[AvatarQA] %s",s)
    exec_console_cmd("flush")
 end
 RegisterScriptCallback("actor_on_update",function()
   if not GameLoaded or zone_profiles.busy() or level.name()=="fake_start" then return end
   local now=time_global()
   if photo and now>=photo then exec_console_cmd("screenshot appearance") photo=nil end
   if now<at then return end
   at=now+250
   local ok,err=pcall(function()
    local a=db.actor
    local function wear(sec,slot)
      local old=a:item_in_slot(slot)
      if old then a:move_to_ruck(old) end
      if sec then a:move_to_slot(assert(level.object_by_id(items[sec]),sec),slot,true) end
    end
    if not deadline then
      if not guest then
       local n=ini_sys:line_count("az_bodies")
       for i=0,n-1 do
        local _,body=ini_sys:r_line("az_bodies",i,"","")
        local key="actors\\az_player\\"..body.."~face01~none"
        game.prefetch_model(key)
        assert(game.model_prefetched(key),key)
       end
       for _,gear in ipairs({"ach7ex","seva","light","battle","tactic","resp","gp5","cloth","sealed"}) do
        local key="actors\\az_player\\stalker_nebo_b~face06~"..gear
        game.prefetch_model(key)
        assert(game.model_prefetched(key),key)
       end
       log("LOADED "..n.." bodies + 9 helmet models")
      end
      log("READY "..a:get_visual_name())
      deadline=now+175000
      at=now+4000
      return
    end
    if now>deadline then error("timeout stage "..stage) end
    local peer=XrrPlayers():GetPeerCount()>0 and level.object_by_id(XrrPlayers():GetPeerLocalIdAt(1))
    if not peer and stage<=9 then return end
    if stage==0 and not guest and not waiting then waiting=true at=now+6200 return end
    if stage>0 then
     local l=a:get_visual_name()
     local want=({"stalker_hero_1~%w+~none","stalker_nebo_b~%w+~none",guest and "~tactic" or "~battle","stalker_ghillie","stalker_ghillie",guest and "stalker_neutral4a" or "stalker_dolg_4","stalker_soldier_9_proto","stalker_neutral_1~%w+~none","stalker_hero_1~%w+~none"})[stage]
     if want then assert(l:find(want),l.." expected "..want) end
     local r=peer and peer:get_visual_name() or "-"
     log(stage.." local="..l.." remote="..r)
     if stage==2 or stage==3 then assert(l:find("stalker_nebo_b~",1,true),l) end
     if stage==4 or stage==5 then assert(l:find("stalker_ghillie",1,true) and not l:find("~"),l) end
     if stage==6 or stage==7 then assert(not l:find("~") and not ini_sys:r_bool(a:item_in_slot(7):section(),"helmet_avaliable"),l) end

     if peer and stage<9 then
       local p=peer:position()
       local dir=peer:direction()
       local distance=stage==8 and -.65 or .65
       local pos=vector():set(p.x+dir.x*distance+dir.z*.29,p.y+1.69,p.z+dir.z*distance-dir.x*.29)
       local look=vector():set(p.x-pos.x,-.09,p.z-pos.z):normalize()
       level.set_cam_custom_position_direction(pos,vector():set(look:getH(),look:getP(),0))
       photo=now+800
     end
     local lf,rf=l:match("~(face%d+)~"),r:match("~(face%d+)~")
     if lf then mine=mine or lf assert(mine==lf,"local face changed") end
     if rf then theirs=theirs or rf assert(theirs==rf,"peer face changed") end
    end
    if stage==0 then
      for _,sec in ipairs({"bandit_exo_outfit","dolg_exo_outfit","ghillie_outfit","cs_heavy_outfit","military_proto_exo_outfit","novice_outfit","helm_battle","helm_tactic","helm_exo","scientific_outfit"}) do
        items[sec]=alife_create_item(sec,a,{cond=1}).id
      end
      wear(nil,12) wear(nil,7)
    elseif stage==1 then wear("cs_heavy_outfit",7)
    elseif stage==2 then wear(guest and "helm_tactic" or "helm_battle",12)
    elseif stage==3 then wear("ghillie_outfit",7)
    elseif stage==4 then assert(a:item_in_slot(12),"ghillie lost helmet") wear(nil,12)
    elseif stage==5 then wear(guest and "bandit_exo_outfit" or "dolg_exo_outfit",7)
    elseif stage==6 then wear("military_proto_exo_outfit",7)
    elseif stage==7 then wear("novice_outfit",7)
    elseif stage==8 then wear(nil,7)
    elseif stage==9 then
      assert(mine and theirs,"missing modular avatar")
      log("DONE")
      at=now+(guest and 3500 or 8000)
      stage=10
      return
    else exec_console_cmd("quit") at=math.huge return end
    stage=stage+1 at=now+4500
   end)
   if not ok then log("FAIL "..tostring(err)) exec_console_cmd("quit") at=math.huge end
 end)
end
