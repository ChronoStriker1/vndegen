use anyhow::Result;

use crate::dll::DllMemory;
use crate::memory::IntRef;
use crate::nls::cell_width;
use crate::system::System;

const END: i32 = 1;
const TEXT: i32 = 2;
const BREAK: i32 = 3;
const PAGE: i32 = 4;
const SET_INDENT: i32 = 5;
const CLEAR_INDENT: i32 = 6;

const NAME_START: char = '\u{1}';
const NAME_END: char = '\u{2}';
const CONTROL: char = '\u{5}';
const QUOTE: char = '\u{8}';

#[derive(Debug, Clone, Default, PartialEq)]
pub struct RlBabel {
    text: Vec<char>,
    at: usize,
    speaker: Option<String>,
    quoted: bool,
    pending: Option<i32>,
    name_due: bool,
}

struct Cursor {
    x: i32,
    indent: i32,
    line: i32,
    rows: i32,
    limit: i32,
    size: i32,
    name_mod: i32,
}

impl Cursor {
    fn of(sys: &System) -> Self {
        let index = sys.text.active;
        let config = &sys.text.windows[index];
        let state = &sys.text.states[index];
        Self {
            x: state.x,
            indent: state.indent,
            line: state.line,
            rows: config.moji_cnt.1.max(1),
            limit: config.moji_cnt.0 * (config.moji_size + config.moji_rep.0),
            size: state.size_override.unwrap_or(config.moji_size),
            name_mod: config.name_mod,
        }
    }

    fn line_end(&self) -> i32 {
        if self.line + 1 >= self.rows { PAGE } else { BREAK }
    }
}

enum Token {
    Control(i32),
    Text(String, i32),
}

fn advance(sys: &mut System, size: i32, c: char) -> i32 {
    crate::textout::char_advance(sys, size, 0, c)
}

fn shown(c: char, quoted: bool) -> String {
    match c {
        QUOTE if quoted => "\"".to_owned(),
        QUOTE => " \"".to_owned(),
        other => other.to_string(),
    }
}

fn width(sys: &mut System, size: i32, text: &str) -> i32 {
    text.chars().map(|c| advance(sys, size, c)).sum()
}

fn is_space(c: char) -> bool {
    c == ' ' || c == '\u{3000}'
}

fn joins_word(c: char) -> bool {
    c == QUOTE || (c > ' ' && cell_width(c) == 1)
}

fn string_ref(value: i32) -> (u8, i32) {
    ((value >> 16) as u8, value & 0xffff)
}

impl RlBabel {
    pub fn call(&mut self, sys: &mut System, memory: &mut dyn DllMemory, args: [i32; 5]) -> Result<i32> {
        match args[0] {
            10 => {
                let (bank, index) = string_ref(args[1]);
                self.text = memory.string(bank, index)?.chars().collect();
                self.at = 0;
                self.quoted = false;
                self.pending = None;
                self.name_due = false;
                Ok(1)
            }
            12 => {
                let (code, text, x) = match self.next(sys) {
                    Token::Control(code) => (code, String::new(), Cursor::of(sys).x),
                    Token::Text(text, x) => (TEXT, text, x),
                };
                let (bank, index) = string_ref(args[1]);
                memory.set_string(bank, index, text)?;
                let (bank, index) = string_ref(args[2]);
                if let Some(target) = IntRef::from_bytecode(bank, index) {
                    memory.set(target.bank, target.index, x)?;
                }
                Ok(code)
            }
            13 => {
                self.name_due = self.speaker.is_some();
                Ok(1)
            }
            200 => Ok(1),
            _ => Ok(0),
        }
    }

    fn next(&mut self, sys: &mut System) -> Token {
        if let Some(code) = self.pending.take() {
            return Token::Control(code);
        }
        let cursor = Cursor::of(sys);
        if std::mem::take(&mut self.name_due)
            && let Some(name) = self.speaker.clone()
        {
            return self.name(sys, &cursor, name);
        }
        while let Some(&c) = self.text.get(self.at) {
            match c {
                NAME_START => {
                    let rest = &self.text[self.at + 1..];
                    let length = rest.iter().position(|&c| c == NAME_END).unwrap_or(rest.len());
                    let name: String = rest[..length].iter().collect();
                    self.at += length + 2;
                    self.speaker = Some(name.clone());
                    return self.name(sys, &cursor, name);
                }
                CONTROL => {
                    let code = self.text.get(self.at + 1).map_or(END, |&code| code as i32);
                    self.at += 2;
                    return Token::Control(if code == BREAK { cursor.line_end() } else { code });
                }
                _ if is_space(c) => {
                    self.at += 1;
                    let trailing = self.text[self.at..].iter().all(|&c| is_space(c));
                    if trailing || (cursor.x <= cursor.indent && cursor.line > 0) {
                        continue;
                    }
                    let x = cursor.x + advance(sys, cursor.size, c);
                    if x > cursor.limit {
                        continue;
                    }
                    return Token::Text(c.to_string(), x);
                }
                _ => {
                    let starts_word = cursor.x > cursor.indent
                        && (self.at == 0 || !joins_word(self.text[self.at - 1]) || !joins_word(c));
                    let glyph = shown(c, self.quoted);
                    let needed = if starts_word { self.word_width(sys, cursor.size) } else { width(sys, cursor.size, &glyph) };
                    if cursor.x > cursor.indent && cursor.x + needed > cursor.limit {
                        return Token::Control(cursor.line_end());
                    }
                    self.at += 1;
                    if c == QUOTE {
                        self.quoted = !self.quoted;
                        if self.quoted && sys.text.windows[sys.text.active].indent_use {
                            self.pending = Some(SET_INDENT);
                        } else if !self.quoted {
                            self.pending = Some(CLEAR_INDENT);
                        }
                    }
                    let x = cursor.x + width(sys, cursor.size, &glyph);
                    return Token::Text(glyph, x);
                }
            }
        }
        Token::Control(END)
    }

    fn name(&self, sys: &mut System, cursor: &Cursor, name: String) -> Token {
        let x = match cursor.name_mod {
            1 => cursor.x,
            mode => {
                let mut x = cursor.x + name.chars().map(|c| advance(sys, cursor.size, c)).sum::<i32>();
                if mode != 3 {
                    x += advance(sys, cursor.size, '\u{3000}');
                }
                x
            }
        };
        Token::Text(format!("【{name}】"), x)
    }

    fn word_width(&self, sys: &mut System, size: i32) -> i32 {
        let mut quoted = self.quoted;
        let mut total = 0;
        let mut end = self.at;
        for (offset, &c) in self.text[self.at..].iter().enumerate() {
            if offset > 0 && !(joins_word(c) || (c == QUOTE && quoted)) {
                break;
            }
            total += width(sys, size, &shown(c, quoted));
            end = self.at + offset + 1;
            if c == QUOTE {
                quoted = !quoted;
            }
            if offset == 0 && cell_width(c) == 2 {
                break;
            }
        }
        match self.text.get(end) {
            Some(&space) if is_space(space) => total + advance(sys, size, space),
            _ => total,
        }
    }
}

#[cfg(test)]
mod tests {
    use std::collections::HashMap;

    use super::*;

    #[derive(Default)]
    struct Memory {
        ints: HashMap<(u8, i32), i32>,
        strings: HashMap<(u8, i32), String>,
    }

    impl DllMemory for Memory {
        fn bank(&mut self, _: u8) -> Result<&mut [i32]> {
            anyhow::bail!("unused")
        }

        fn set(&mut self, bank: u8, index: i32, value: i32) -> Result<()> {
            self.ints.insert((bank, index), value);
            Ok(())
        }

        fn string(&mut self, bank: u8, index: i32) -> Result<String> {
            Ok(self.strings.get(&(bank, index)).cloned().unwrap_or_default())
        }

        fn set_string(&mut self, bank: u8, index: i32, value: String) -> Result<()> {
            self.strings.insert((bank, index), value);
            Ok(())
        }
    }

    const BUFFER: i32 = 0x12_076c;
    const PEN: i32 = 0x2_0001;

    fn lay_out(text: &str) -> Vec<(i32, String)> {
        let mut sys = System::default();
        sys.text.proportional = true;
        let config = &mut sys.text.windows[0];
        config.moji_size = 22;
        config.moji_rep = (-1, 6);
        config.moji_cnt = (32, 3);
        config.indent_use = true;
        config.name_mod = 1;
        let mut memory = Memory::default();
        memory.strings.insert((0x12, 1900), text.to_owned());
        let mut babel = RlBabel::default();
        babel.call(&mut sys, &mut memory, [10, BUFFER, 0, 0, 0]).unwrap();
        let mut lines = vec![(0, String::new())];
        loop {
            let code = babel.call(&mut sys, &mut memory, [12, BUFFER, PEN, 0, 0]).unwrap();
            let state = &mut sys.text.states[0];
            match code {
                TEXT => {
                    let chunk = memory.strings[&(0x12, 1900)].clone();
                    if !chunk.starts_with('【') {
                        lines.last_mut().unwrap().1.push_str(&chunk);
                    }
                    state.x = memory.ints[&(2, 1)];
                }
                BREAK => {
                    state.x = state.indent;
                    state.line += 1;
                    lines.push((state.x, String::new()));
                }
                SET_INDENT => state.indent = state.x,
                CLEAR_INDENT => state.indent = 0,
                END => return lines,
                other => panic!("unexpected code {other}"),
            }
        }
    }

    #[test]
    fn wraps_speech_as_the_pc_does() {
        let lines = lay_out("\u{1}Tomoyo\u{2}\u{8}Each one of these will become a memory of the time we spend together.\u{8} ");
        assert_eq!(
            lines,
            [(0, " \"Each one of these will become a memory of the time we ".to_owned()), (22, "spend together.\"".to_owned())]
        );
        let lines = lay_out("\u{1}Tomoyo\u{2}\u{8}I'll be sure to mark the day you became independent on the calendar later.\u{8} ");
        assert_eq!(lines[1], (22, "calendar later.\"".to_owned()));
    }

    #[test]
    fn narration_wraps_at_the_margin() {
        let lines = lay_out("Ignoring my opinion, she continues to talk and smile to herself. ");
        assert_eq!(lines, [(0, "Ignoring my opinion, she continues to talk and smile to ".to_owned()), (0, "herself.".to_owned())]);
    }
}
