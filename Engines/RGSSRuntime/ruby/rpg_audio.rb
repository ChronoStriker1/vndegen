module RPG
  class ME < AudioFile
    def play
      if @name.empty? then Audio.me_stop
      else Audio.me_play("Audio/ME/#{@name}", @volume, @pitch)
      end
    end

    def self.stop = Audio.me_stop
    def self.fade(time) = Audio.me_fade(time)
  end

  class SE < AudioFile
    def play
      Audio.se_play("Audio/SE/#{@name}", @volume, @pitch) unless @name.empty?
    end

    def self.stop = Audio.se_stop
  end
end
