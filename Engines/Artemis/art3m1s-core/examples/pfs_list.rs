fn matches_grep(path: &std::path::Path, grep: Option<&str>) -> bool {
    grep.map_or(true, |g| {
        path.to_string_lossy()
            .to_lowercase()
            .contains(&g.to_lowercase())
    })
}

fn main() {
    let path = std::env::args().nth(1).unwrap();
    let enc = std::env::args().nth(2).unwrap_or("utf-8".into());
    let enc = encoding_rs::Encoding::for_label(enc.as_bytes()).unwrap();
    let grep = std::env::var("PFS_GREP").ok();
    match art3m1s_core::archive::PfsArchive::open_with_encoding(std::path::Path::new(&path), enc) {
        Ok(a) => {
            let e: Vec<_> = a.entries().collect();
            println!("{} entries", e.len());
            for x in e.iter().filter(|x| matches_grep(x.path(), grep.as_deref())) {
                println!("{} {}", x.path().display(), x.size());
            }
        }
        Err(e) => println!("ERR {e}"),
    }
}

#[cfg(test)]
mod tests {
    use super::matches_grep;
    use std::path::Path;

    #[test]
    fn grep_matches_case_insensitively() {
        assert!(matches_grep(Path::new("Image/bg.png"), Some("Image")));
        assert!(matches_grep(Path::new("Image/bg.png"), Some("IMAGE/BG")));
        assert!(!matches_grep(Path::new("Image/bg.png"), Some("Sound")));
        assert!(matches_grep(Path::new("Image/bg.png"), None));
    }
}
