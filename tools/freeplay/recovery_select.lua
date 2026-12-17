    if self.remote and not self.submitted then
        if self.mode=="character" then self:new_character() return end
        if self.mode=="maker" then
            self.call:SetText("TestBuddy")
            self:pick_penalty("death_money",3) self:pick_penalty("death_items",-1) self:begin_character()
            printf("[ExoQA] submit=%s",tostring(self.submitted))
            return
        end
    end