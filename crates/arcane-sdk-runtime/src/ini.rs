use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct IniDocument {
    sections: BTreeMap<String, BTreeMap<String, String>>,
}

impl IniDocument {
    pub fn parse(input: &str) -> Self {
        let mut sections = BTreeMap::<String, BTreeMap<String, String>>::new();
        let mut current_section = String::new();

        for line in input.lines() {
            let mut trimmed = line.trim().to_owned();
            if trimmed.is_empty() || trimmed.starts_with(';') || trimmed.starts_with('#') {
                continue;
            }

            if trimmed.starts_with('[') && trimmed.ends_with(']') {
                trimmed.pop();
                current_section = trimmed[1..].trim().to_ascii_lowercase();
                sections.entry(current_section.clone()).or_default();
                continue;
            }

            let Some((key, value)) = trimmed.split_once('=') else {
                continue;
            };

            let key = key.trim().to_ascii_lowercase();
            let mut value = value.trim().to_owned();
            if let Some((before, _)) = value.split_once(';') {
                value = before.trim().to_owned();
            }
            if let Some((before, _)) = value.split_once('#') {
                value = before.trim().to_owned();
            }

            if key.is_empty() || value.is_empty() {
                continue;
            }

            sections
                .entry(current_section.clone())
                .or_default()
                .insert(key, value);
        }

        Self { sections }
    }

    pub fn load_first(
        candidates: impl IntoIterator<Item = PathBuf>,
    ) -> anyhow::Result<Option<LoadedIni>> {
        for candidate in candidates {
            if !candidate.exists() {
                continue;
            }

            let contents = std::fs::read_to_string(&candidate)?;
            return Ok(Some(LoadedIni {
                path: candidate,
                document: Self::parse(&contents),
            }));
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
    let primary_name = primary_name.as_ref();
    [
        PathBuf::from("config").join(primary_name),
        PathBuf::from(primary_name),
    ]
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
