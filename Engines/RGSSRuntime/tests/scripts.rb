# Run with the runtime's Ruby: ruby Engines/RGSSRuntime/tests/scripts.rb
require 'tmpdir'
require 'zlib'
require_relative '../ruby/common'
require_relative '../ruby/rpg3_data'
require_relative '../ruby/rpg_audio'
require_relative '../ruby/rpg3'

def load_data(_path) = $test_sections

failures = []
check = lambda do |name, &test|
  test.call
  puts "PASS #{name}"
rescue Exception => error
  failures << name
  warn "FAIL #{name}: #{error.class}: #{error.message.to_s.scrub}"
end

[1, 2, 3].each do |version|
  check.call("RGSS#{version} loads a BOM before a block comment without moving lines") do
    $RGSS_VERSION = version
    $test_sections = [[0, 'Block comment', Zlib::Deflate.deflate("\uFEFF=begin\ncomment\n=end\n$test_script_line = __LINE__\n")]]
    $test_script_line = nil
    rgss_run_scripts('unused')
    raise 'script did not run on its original line' unless $test_script_line == 4
  end
end

check.call('XP and VX rewrite a when-colon but leave colons in strings alone') do
  $RGSS_VERSION = 1
  valid = "case 0\nwhen 0 then $test_when = \"Status: Normal\"\nend\n"
  raise 'valid source changed' unless rgss_compatible_source(valid) == valid
  old = "case 2\nwhen 1: $test_when = 'one: a'\nwhen \"b: \": $test_when = 'x'\nwhen 2: $test_when = \"two: b\"\nend\n"
  eval(rgss_compatible_source(old))
  raise "when-colon rewrite gave #{$test_when.inspect}" unless $test_when == 'two: b'
end

check.call('a BOM inside a script string stays intact') do
  $test_sections = [[0, 'String', Zlib::Deflate.deflate("$test_script_text = \"\uFEFFtext\"\n")]]
  rgss_run_scripts('unused')
  raise 'embedded BOM changed' unless $test_script_text == "\uFEFFtext"
end

check.call('syntax errors with invalid UTF-8 name the section and line') do
  $RGSS_SCRIPTS = [[0, '日本語', '', '']]
  error = SyntaxError.new("{0000}:2: unexpected token \xFF".force_encoding(Encoding::UTF_8))
  description = rgss_describe_error(error)
  raise 'section or line missing' unless description.include?("Script '日本語' line 2: SyntaxError")
  raise 'error message missing' unless description.include?('unexpected token')
  raise 'description is not valid UTF-8' unless description.encoding == Encoding::UTF_8 && description.valid_encoding?
end

check.call('script records keep their ID, name, compressed bytes and runnable source') do
  source = "\uFEFF=begin\ncomment\n=end\n$test_script_line = __LINE__\n"
  compressed = Zlib::Deflate.deflate(source)
  $test_sections = [[42, '再実行', compressed]]
  rgss_run_scripts('unused')
  section = $RGSS_SCRIPTS.fetch(0)
  raise 'script record changed' unless section[0, 3] == [42, '再実行', compressed]
  $test_script_line = nil
  eval(section.fetch(3), TOPLEVEL_BINDING, '{0000}', 1)
  raise 'stored source did not run on its original line' unless $test_script_line == 4
end

check.call('VX Ace features accept defaults and game-supplied values') do
  feature = RPG::BaseItem::Feature.new
  raise 'feature defaults changed' unless [feature.code, feature.data_id, feature.value] == [0, 0, 0]
  value = { rate: 0.5 }
  feature = RPG::BaseItem::Feature.new(23, 4, value)
  raise 'feature arguments lost' unless [feature.code, feature.data_id, feature.value] == [23, 4, value]
end

check.call('VX Ace effects accept defaults and game-supplied values') do
  effect = RPG::UsableItem::Effect.new
  raise 'effect defaults changed' unless [effect.code, effect.data_id, effect.value1, effect.value2] == [0, 0, 0, 0]
  effect = RPG::UsableItem::Effect.new(11, 2, 0.5, 30)
  raise 'effect arguments lost' unless [effect.code, effect.data_id, effect.value1, effect.value2] == [11, 2, 0.5, 30]
end

check.call('VX Ace event and move commands retain their arguments') do
  command = RPG::EventCommand.new(101, 2, ['text'])
  raise 'event command arguments lost' unless [command.code, command.indent, command.parameters] == [101, 2, ['text']]
  move = RPG::MoveCommand.new(14, [3, 4])
  raise 'move command arguments lost' unless [move.code, move.parameters] == [14, [3, 4]]
end

%w[rpg1_data.rb rpg2_data.rb].each do |file|
  check.call("#{file} data classes accept constructor arguments") do
    ns = Module.new
    ns.const_set(:Table, Struct.new(:xsize, :ysize, :zsize))
    ns.module_eval(File.rgss_read(File.expand_path("../ruby/#{file}", __dir__)), file)
    rpg = ns::RPG
    audio = rpg::AudioFile.new('bgm', 80, 110)
    raise 'audio arguments lost' unless [audio.name, audio.volume, audio.pitch] == ['bgm', 80, 110]
    event = rpg::Event.new(5, 7)
    raise 'event arguments lost' unless [event.x, event.y] == [5, 7]
    command = rpg::EventCommand.new(101, 2, ['text'])
    raise 'event command arguments lost' unless [command.code, command.indent, command.parameters] == [101, 2, ['text']]
    map = rpg::Map.new(20, 15)
    raise 'map arguments lost' unless [map.width, map.height, map.data.xsize, map.data.ysize] == [20, 15, 20, 15]
    move = rpg::MoveCommand.new(14, [3, 4])
    raise 'move command arguments lost' unless [move.code, move.parameters] == [14, [3, 4]]
  end
end

check.call('runtime errors name their script section') do
  $test_sections = [[0, 'Runtime section', Zlib::Deflate.deflate("raise 'runtime detail'\n")]]
  begin
    rgss_run_scripts('unused')
  rescue RuntimeError => error
    description = rgss_describe_error(error)
    raise 'runtime section missing' unless description.include?("Script 'Runtime section' line 1: RuntimeError")
    raise 'runtime message missing' unless description.include?('runtime detail')
  else
    raise 'script did not raise'
  end
end

check.call('GetCursorPos writes the pointer in game pixels, inside the screen') do
  require_relative '../ruby/win32api'
  Object.const_set(:Graphics, Module.new) unless defined?(Graphics)
  Graphics.define_singleton_method(:width) { 640 }
  Graphics.define_singleton_method(:height) { 480 }
  Object.const_set(:Input, Module.new) unless defined?(Input)
  get = Win32API.new('user32', 'GetCursorPos', 'p', 'i')
  {[0.65, 0.775] => [416, 372], [0.0, 0.0] => [0, 0], [1.0, 1.0] => [639, 479], [-0.2, 1.5] => [0, 479]}.each do |pos, want|
    Input.define_singleton_method(:rgss_mouse_pos) { pos }
    buffer = "\0" * 8
    raise "returned #{get.call(buffer)}" unless get.call(buffer) == 1
    raise "#{pos} gave #{buffer.unpack('l2')}, want #{want}" unless buffer.unpack('l2') == want
  end
end

check.call('Dir.glob and Dir.entries work when game folders contain glob characters') do
  Dir.mktmpdir do |root|
    game = File.join(root, '[Circle] {Title}')
    save = File.join(root, '[Save] {Title}')
    Dir.rgss_mkdir(game)
    Dir.rgss_mkdir(File.join(game, 'Graphics'))
    Dir.rgss_mkdir(File.join(game, 'Graphics', 'Pictures'))
    File.rgss_open(File.join(game, 'Graphics', 'Pictures', 'Hero.PNG'), 'wb') { |f| f.write('x') }
    Kernel.define_singleton_method(:rgss_game_dirs) { [save, game] }
    found = Dir.glob('Graphics/Pictures/*.png')
    raise "glob gave #{found.inspect}" unless found == ['Graphics/Pictures/Hero.PNG']
    entries = Dir.entries('graphics')
    raise "entries gave #{entries.inspect}" unless entries.include?('Pictures')
    File.rgss_open(File.join(game, 'Save1.rxdata'), 'wb') { |f| f.write('x') }
    File.rgss_open(File.join(game, 'Auto1.rxdata'), 'wb') { |f| f.write('x') }
    multi = Dir['Save*.rxdata', 'Auto*.rxdata']
    raise "Dir[] gave #{multi.inspect}" unless multi == ['Save1.rxdata', 'Auto1.rxdata']
  end
end

check.call('MultiByteToWideChar and WideCharToMultiByte handle length -1 with terminating NUL') do
  require_relative '../ruby/win32api'
  mb2wc = Win32API.new('kernel32', 'MultiByteToWideChar', 'ilpipi', 'i')
  wc2mb = Win32API.new('kernel32', 'WideCharToMultiByte', 'ilpipipp', 'i')
  count = mb2wc.call(65_001, 0, 'abc', -1, nil, 0)
  raise "mb2wc count gave #{count}, want 4" unless count == 4
  wbuf = "\xFF".b * (count * 2)
  written = mb2wc.call(65_001, 0, 'abc', -1, wbuf, count)
  raise "mb2wc wrote #{written} (#{wbuf.inspect})" unless written == 4 && wbuf == "abc\0".encode('UTF-16LE').b
  stopped = mb2wc.call(65_001, 0, "a\0bc", -1, nil, 0)
  raise "mb2wc NUL stop gave #{stopped}, want 2" unless stopped == 2
  exact = mb2wc.call(65_001, 0, 'abc', 3, nil, 0)
  raise "mb2wc explicit length gave #{exact}, want 3" unless exact == 3

  wide = 'abc'.encode('UTF-16LE').b
  mcount = wc2mb.call(65_001, 0, wide, -1, nil, 0, nil, nil)
  raise "wc2mb count gave #{mcount}, want 4" unless mcount == 4
  mbuf = "\xFF".b * mcount
  mwritten = wc2mb.call(65_001, 0, wide, -1, mbuf, mcount, nil, nil)
  raise "wc2mb wrote #{mwritten} (#{mbuf.inspect})" unless mwritten == 4 && mbuf == "abc\0".b
  wstop = wc2mb.call(65_001, 0, "a\0bc".encode('UTF-16LE').b, -1, nil, 0, nil, nil)
  raise "wc2mb NUL stop gave #{wstop}, want 2" unless wstop == 2
  wexact = wc2mb.call(65_001, 0, wide, 3, nil, 0, nil, nil)
  raise "wc2mb explicit length gave #{wexact}, want 3" unless wexact == 3
end

check.call('GetWindowText reads Title from Game.ini') do
  require_relative '../ruby/win32api'
  Kernel.define_singleton_method(:rgss_read_game_file) { |name| name.casecmp?('Game.ini') ? "[Game]\r\nTitle=My Game\r\n" : nil }
  len = Win32API.new('user32', 'GetWindowTextLength', 'l', 'i').call(Win32API::WINDOW)
  raise "length gave #{len}, want 7" unless len == 7
  buf = "\0" * 32
  got = Win32API.new('user32', 'GetWindowText', 'lpi', 'i').call(Win32API::WINDOW, buf, 32)
  raise "text gave #{got} (#{buf[0, got].inspect})" unless got == 7 && buf[0, 8] == "My Game\0"
end

abort "#{failures.length} failed checks" unless failures.empty?
