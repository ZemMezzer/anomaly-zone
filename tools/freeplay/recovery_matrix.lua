-- Load after zone_freeplay in an isolated, populated QA world.
local function matrix()
    local graph,levels=game_graph(),game.zone_levels()
    local cases,errors,homes=0,0,0
    local count=0
    for _ in pairs(levels) do count=count+1 end
    assert(count>=34 and #zone_recovery.factions==12)
    for _,f in ipairs(zone_recovery.factions) do
        local list=zone_recovery.camps(f)
        local home
        for i,c in ipairs(list) do
            if c[6]==1 then home=i end
            assert(graph:valid_vertex_id(c[1]) and c.lv and c.lv>=0)
            if f=="freedom" and c.map=="l05_bar" then assert(c[5]==0) end
        end
        assert(home,f)
        for _,gv in pairs(levels) do
            local name=alife():level_name(graph:vertex(gv):level_id())
            local index,wipe=game.zone_recovery({{0,2},{1,2}},list,gv)
            local c=list[index]
            local ok=wipe and c and (c[5]>0 or index==home) and
                (c.group==f or not game_relations.is_factions_enemies(f,c.group)) and
                not c.map:find("lab") and not c.map:find("underground")
            if not ok then errors=errors+1 end
            cases=cases+1
            if index==home then homes=homes+1 end
            printf("[RecoveryQA] %s %s %s %s %s",ok and "OK" or "FAIL",f,name,c and c.map or "-",c and c.key or "-")
        end
        for _,c in ipairs(list) do
            if c[5]>0 then
                local atCamp=game.zone_recovery({{0,2}},list,c[1])
                assert(atCamp and list[atCamp][1]==c[1],c.key)
            end
        end
        for _,c in ipairs(list) do c[5]=0 end
        assert(game.zone_recovery({{0,2}},list,db.actor:game_vertex_id())==home)
        assert(not game.zone_recovery({{0,1}},list,db.actor:game_vertex_id()))
        assert(not game.zone_recovery({{0,0},{1,2}},list,db.actor:game_vertex_id()))
    end
    printf("[RecoveryQA] cases=%s errors=%s home=%s",cases,errors,homes)
    assert(errors==0)
end
