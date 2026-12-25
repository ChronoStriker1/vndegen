require 'fileutils'
require 'open3'
require 'tmpdir'
require 'zlib'

rgssrun = ARGV[0] or abort 'usage: ruby save_data.rb path/to/rgssrun'

GAME = <<~'RUBY'
  save_data({ 'slot' => 1, 'hp' => 42 }, 'Saves/Save1.rvdata2')
  loaded = load_data('Saves/Save1.rvdata2')
  msgbox("#{loaded['slot']}:#{loaded['hp']}")
  exit
RUBY

Dir.mktmpdir do |dir|
  game = File.join(dir, 'game')
  save = File.join(dir, 'save')
  FileUtils.mkdir_p(File.join(game, 'Data'))
  FileUtils.mkdir_p(File.join(game, 'Saves'))
  FileUtils.mkdir_p(save)
  File.write(File.join(game, 'Game.ini'), "[Game]\r\nRTP=\r\nScripts=Data\\Scripts.rvdata2\r\nTitle=save\r\n")
  File.binwrite(File.join(game, 'Data', 'Scripts.rvdata2'), Marshal.dump([[1, 'save'.b, Zlib::Deflate.deflate(GAME.b).b]]))
  out, status = Open3.capture2e(rgssrun, '--ini', File.join(game, 'Game.ini'), '--save', save, '--frames', '60')
  abort "FAIL rgssrun failed:\n#{out}" unless status.success?
  got = out[/^msgbox \d+: (.*)$/, 1]
  abort "FAIL msgbox gave #{got.inspect}, want '1:42'\n#{out}" unless got == '1:42'
  saved = File.join(save, 'Saves', 'Save1.rvdata2')
  abort "FAIL save file missing at #{saved}" unless File.file?(saved)
  abort 'FAIL save was written into game folder' if File.exist?(File.join(game, 'Saves', 'Save1.rvdata2'))
  puts 'PASS save_data creates missing subfolders in the save directory'
end
