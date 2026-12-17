self.optsAt=self.optsAt or time_global()+1800
if time_global()>=self.optsAt and not level.present() then
 self.optsAt=math.huge
 local ok,err=pcall(function()
   assert(getFS():update_path("$app_data_root$",""):lower():find("recoveryqa",1,true))
   self:zone_open("worlds")
   local b=self.zone_browser
   b:add_entry()
   b.input:SetText("MultiTeam5")
   b:cycle("difficulty")
   b:cycle("emission",false,-1)
   b:cycle("psi_storm",false,-1)
   b:proceed()
   b:new_character()
   b.call:SetText("HostTeam5")
   b:pick_penalty("death_money",3)
   b:pick_penalty("death_items",-1)
   printf("[OptQA] Penalties %s %s",b.death_money,b.death_items)
   b:begin_character()
   printf("[OptQA] new expedition")
 end)
 if ok then return end
 if not ok then printf("! [OptQA] %s",tostring(err)) end
 exec_console_cmd("flush")
 exec_console_cmd("quit")
end