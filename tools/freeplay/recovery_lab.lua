local orig=on_game_start
function on_game_start()
 orig()
 local at=0
 RegisterScriptCallback("actor_on_update",function()
    if not GameLoaded or zone_profiles.busy() or level.name()=="fake_start" then return end
    if at==0 then at=time_global()+9500 end
    if time_global()<at then return end
    at=math.huge
    local ok,e=pcall(function()
        local w=alife_storage_manager.get_state().zone_freeplay_world
        printf("[LabQA] level %s phase %s",level.name(),tostring(w.labtest))
        if not w.labtest then
            matrix()
            printf("[LabQA] money %s, fee %s",game.translate_string("bar_arena_manager_game_100"),string.format(game.translate_string("ui_zone_death_fee"),320,xrr_currency.suffix()))
            for _,gv in pairs(game.zone_levels()) do
                local v=game_graph():vertex(gv)
                if alife():level_name(v:level_id())=="l03u_agr_underground" then
                    w.labtest=1
                    ChangeLevel(v:level_point(),v:level_vertex_id(),gv,VEC_ZERO)
                    return
                end
            end
            error("no underground map")
        elseif w.labtest==1 then
            assert(level.name()=="l03u_agr_underground")
            w.labtest=2
            local flags={ret_value=true}
            SendScriptCallback("actor_on_before_death",db.actor,flags)
            assert(not flags.ret_value)
            at=time_global()+25000
        else
            assert(level.name()=="l03_agroprom" and not active and not zone_recovery.waiting())
            assert(db.actor:money()==1280)
            assert(next(w.death_bags))
            printf("[LabQA] PASS")
            exec_console_cmd("quit")
        end
    end)
    if not ok then printf("! [LabQA] FAIL %s",tostring(e)) exec_console_cmd("quit") end
 end)
end
