use anyhow::Context;
use std::collections::BTreeMap;
use std::io::ErrorKind;
use std::path::{Path, PathBuf};

pub(crate) enum IniLine<'a> {
    Section(&'a str),
    Entry(&'a str, &'a str),
}

pub(crate) fn lines(input: &str) -> impl Iterator<Item = IniLine<'_>> {
    input
        .trim_start_matches('\u{feff}')
        .lines()
        .filter_map(|line| {
            let line = line.trim();
            if line.starts_with([';', '#']) {
                return None;
            }
            if let Some(section) = line.strip_prefix('[').and_then(|s| s.strip_suffix(']')) {
                return Some(IniLine::Section(section.trim()));
            }
            let (key, value) = line.split_once('=')?;
            let key = key.trim();
            let value = value.split(';').next()?.trim();
            if key.is_empty() || value.is_empty() {
                return None;
            }
            Some(IniLine::Entry(key, value))
        })
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct IniDocument {
    sections: BTreeMap<String, BTreeMap<String, String>>,
}

impl IniDocument {
    pub fn parse(input: &str) -> Self {
        let mut document = Self::default();
        let mut section = String::new();
        for line in lines(input) {
            match line {
                IniLine::Section(name) => {
                    section = name.to_ascii_lowercase();
                    document.sections.entry(section.clone()).or_default();
                }
                IniLine::Entry(key, raw) => {
                    let value = raw.split('#').next().unwrap_or_default().trim_end();
                    if !value.is_empty() {
                        document
                            .sections
                            .entry(section.clone())
                            .or_default()
                            .insert(key.to_ascii_lowercase(), value.to_owned());
                    }
                }
            }
        }
        document
    }

    pub fn load_first(
        candidates: impl IntoIterator<Item = PathBuf>,
    ) -> anyhow::Result<Option<LoadedIni>> {
        for path in candidates {
            match std::fs::read_to_string(&path) {
                Ok(text) => {
                    return Ok(Some(LoadedIni {
                        path,
                        document: Self::parse(&text),
                    }));
                }
                Err(error) if error.kind() == ErrorKind::NotFound => continue,
                Err(error) => {
                    return Err(error).with_context(|| format!("reading {}", path.display()));
                }
            }
        }
        Ok(None)
    }

    pub fn section(&self, name: &str) -> Option<&BTreeMap<String, String>> {
        self.sections.get(&name.trim().to_ascii_lowercase())
    }

    pub fn sections(&self) -> &BTreeMap<String, BTreeMap<String, String>> {
        &self.sections
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LoadedIni {
    pub path: PathBuf,
    pub document: IniDocument,
}

pub fn default_ini_candidates(primary_name: impl AsRef<Path>) -> [PathBuf; 2] {
    let name = primary_name.as_ref();
    [Path::new("config").join(name), name.to_owned()]
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_sections_keys_and_comments() {
        let document = IniDocument::parse(
            r#"
            [BattlePass]
            44 = Kill {target} ; inline comment

            [Motion]
            skull = 9000, 9000, Skull, Skull, Alt+1
        "#,
        );

        assert_eq!(
            document
                .section("battlepass")
                .and_then(|section| section.get("44")),
            Some(&"Kill {target}".to_owned())
        );
        assert_eq!(
            document
                .section("motion")
                .and_then(|section| section.get("skull")),
            Some(&"9000, 9000, Skull, Skull, Alt+1".to_owned())
        );
    }
}
