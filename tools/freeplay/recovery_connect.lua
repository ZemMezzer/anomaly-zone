        if self.exo_attempt and self.exo_was_in and not level.present() then exec_console_cmd("quit") return end
        if level.present() then self.exo_was_in=true end
        self.exo_time=self.exo_time or (time_global()+2500)
        if self.exo_time and time_global()>self.exo_time and not self.exo_attempt and not level.present() then
            self.exo_attempt=true

            exec_console_cmd("connect 127.0.0.1:37946")
        end
        if self.exo_attempt and time_global()>self.exo_time+18000 and not level.present() and not XrrNet():IsConnected() then exec_console_cmd("quit") return end
        if not self.exo_note or time_global()>self.exo_note then
            self.exo_note=time_global()+4000
            printf("[TeamQA] menu gm=%s waiting=%s",tostring(XrrNet():IsConnected()),tostring(XrrNet():IsConnecting()))
            exec_console_cmd("flush")
        end