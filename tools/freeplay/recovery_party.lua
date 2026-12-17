-- Isolate scripted deaths from unscheduled combat while waiting for the other process.
local real_death,inject=before_death,false
before_death=function(actor,flags)
    if inject then return real_death(actor,flags) end
    db.actor:set_health_ex(1)
    flags.ret_value=false
end
local orig=on_game_start
function on_game_start()
 orig()
 local phase,nextAt,deadline=0,0,0
 local guest=ISPEER
 local function kill()
    local flags={ret_value=true}
    inject=true
    SendScriptCallback("actor_on_before_death",db.actor,flags)
    inject=false
    assert(not flags.ret_value and falling())
 end
 local function move(far)
    local p=zone_freeplay.faction_camp("stalker",level.name(),db.actor:position(),"factory_complex").pos
    if far then
        local q=vector():set(p.x+85,p.y,p.z)
        local v=level.vertex_id(q)
        if v and v<4294967295 then p=level.vertex_position(v) end
    end
    db.actor:set_actor_position(p)
    printf("[TeamQA] move %s %s %s",tostring(far),p.x,p.z)
 end
 RegisterScriptCallback("actor_on_update",function()
    if not GameLoaded or zone_profiles.busy() or level.name()=="fake_start" then return end
    local now=time_global()
    if deadline==0 then deadline=now+175000 nextAt=now+8000 end
    if now>deadline then printf("![TeamQA] TIMEOUT %s",phase) exec_console_cmd("quit") deadline=math.huge return end
    if now<nextAt then return end
    nextAt=now+500
    local a=db.actor
    local w=alife_storage_manager.get_state().zone_freeplay_world
    local function go(delay)
       printf("[TeamQA] stage=%s waiting=%s cash=%s",phase,tostring(zone_recovery.waiting()),a:money())
       phase=phase+1 nextAt=now+delay
    end
    local ok,e=pcall(function()
      if guest then
        if phase==0 then kill() go(6500)
        elseif phase==1 then assert(zone_recovery.waiting()) exec_console_cmd("screenshot observer") go(500)
        elseif phase==2 and not active then assert(a:money()==1280) exec_console_cmd("screenshot payment") move(true) go(18000)
        elseif phase==3 then kill() go(8000)
        elseif phase==4 then assert(not active and a:money()==1024) printf("[TeamQA] PEER PASS") go(4500)
        elseif phase==5 then exec_console_cmd("quit") go(999999) end
      else
        if phase==0 then move(true) go(500)
        elseif phase==1 and w.fallen and next(w.fallen) then go(9500)
        elseif phase==2 then assert(w.fallen and next(w.fallen)) move(false) go(8500)
        elseif phase==3 then assert(not w.fallen or not next(w.fallen)) kill() go(6500)
        elseif phase==4 then assert(zone_recovery.waiting()) exec_console_cmd("screenshot hostobserver") go(500)
        elseif phase==5 and not active then assert(a:money()==1280) printf("[TeamQA] HOST PASS") go(14000)
        elseif phase==6 then exec_console_cmd("quit") go(999999) end
      end
    end)
    if not ok then printf("![TeamQA] FAIL %s",tostring(e)) exec_console_cmd("quit") nextAt=math.huge end
 end)
end
