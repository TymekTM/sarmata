//! Gramatyki dla edytorów (TextMate dla VS Code i krewnych, plik składni dla Vima
//! y Neovima), wywiedzione wprost ze słownika skryby, by kolorowanie nie rozjechało
//! się z tym, co skryba naprawdę rozumie.

use std::collections::BTreeMap;

use crate::parser::BUILTINS;
use crate::text::normalize;
use crate::words::{COMMENT_STARTERS, KEYWORDS, Kw, NUMBERS};

/// Litera znormalizowana → wszystkie pisownie, z których mogła powstać.
fn letter(c: char) -> String {
    match c {
        ' ' => "\\s+".into(),
        c => spelling(c).unwrap_or_else(|| regex_escape(c)),
    }
}

/// Wspólne dla obu gramatyk: klasa liter, z których mogła powstać litera znormalizowana.
fn spelling(c: char) -> Option<String> {
    Some(match c {
        's' => "[sſś]".into(),
        'a' => "[aáąà]".into(),
        'e' => "[eéęè]".into(),
        'o' => "[oóò]".into(),
        'c' => "[cć]".into(),
        'z' => "[zźż]".into(),
        'l' => "[lł]".into(),
        'n' => "[nń]".into(),
        'u' => "[uv]".into(),
        'i' => "[ijy]".into(),
        _ => return None,
    })
}

fn regex_escape(c: char) -> String {
    if c.is_alphanumeric() {
        c.to_string()
    } else {
        format!("\\{c}")
    }
}

fn pattern(norm: &str) -> String {
    norm.chars().map(letter).collect()
}

/// Najdłuższe najpierw, by „pomnożone” nie stało się „pomnoż” + „one”.
fn longest_first(mut forms: Vec<String>) -> Vec<String> {
    forms.sort_by(|a, b| b.chars().count().cmp(&a.chars().count()).then(a.cmp(b)));
    forms.dedup();
    forms
}

/// Wzór na całe wyrazy.
fn words(forms: Vec<String>) -> String {
    let alts: Vec<String> = longest_first(forms).iter().map(|f| pattern(f)).collect();
    format!(
        "(?i)(?<![\\p{{L}}\\p{{N}}])(?:{})(?![\\p{{L}}\\p{{N}}])",
        alts.join("|")
    )
}

fn scope(kw: Kw) -> &'static str {
    use Kw::*;
    match kw {
        Jesli | Azali | Inaczej | Przeciwnym | Razie | Poki | Czyn | Zawsze | Dla | Kazdy
        | Powtorz | Razy | Przerwij | Pomin | Oddaj | Sprobuj | Biada | Zwany | Rzuc | Zakoncz
        | Potem | Po | Czym | Amen => "keyword.control.sarmata",
        Uczynek | Przyjmujacy | Rod | Ma | Nowy | Niechaj | Bedzie | Odtad => {
            "storage.type.sarmata"
        }
        Prawda | Falsz | Nic | Liczebnik | Pol | Poltora | Ordinal(_) => {
            "constant.language.sarmata"
        }
        Nie | I | Oraz | Albo | Plus | Minus | Podzielone | Pomnozone | Modulo | Wiekszy
        | Mniejszy | Rowny | Rozny | Podzielny | Parzysty | Nieparzysty | Pusty | Dodatni
        | Ujemny | Zawiera | Przewyzsza | Niz | Najmniej | Najwyzej | Iest | Iako => {
            "keyword.operator.sarmata"
        }
        Obwiesc | Rzekl | Zapytaj | Wczytaj | Uczyn | Zwieksz | Zmniejsz | Dodaj | Odejmij
        | Pomnoz | Podziel | Posortuj | Usun | Zapisz | Dopisz | Utworz | Przenies | Wymaz => {
            "support.function.verb.sarmata"
        }
        _ => "keyword.other.sarmata",
    }
}

/// Słowa skryby pogrupowane wedle zakresu TextMate.
fn scoped_words() -> BTreeMap<&'static str, Vec<String>> {
    let mut groups: BTreeMap<&str, Vec<String>> = BTreeMap::new();
    for (form, kw) in KEYWORDS.iter() {
        groups.entry(scope(*kw)).or_default().push(form.clone());
    }
    groups
        .entry("constant.numeric.words.sarmata")
        .or_default()
        .extend(NUMBERS.keys().cloned());
    groups
}

fn builtins() -> Vec<String> {
    BUILTINS.iter().map(|b| normalize(b.0)).collect()
}

fn comment_starters() -> Vec<String> {
    COMMENT_STARTERS.iter().cloned().collect()
}

/// Plik `sarmata.tmLanguage.json`.
pub fn tm_language() -> String {
    let groups = scoped_words();
    let builtins = builtins();
    let comments = comment_starters();

    let mut patterns = vec![
        format!(
            r#"{{ "name": "comment.line.sarmata", "match": {} }}"#,
            json(&format!(
                "(?i)^\\s*{}.*$",
                words(comments).trim_start_matches("(?i)")
            ))
        ),
        r##"{ "include": "#cytat" }"##.to_string(),
        format!(
            r#"{{ "name": "support.function.builtin.sarmata", "match": {} }}"#,
            json(&words(builtins))
        ),
    ];
    for (name, forms) in groups {
        patterns.push(format!(
            r#"{{ "name": {}, "match": {} }}"#,
            json(name),
            json(&words(forms))
        ));
    }
    patterns.push(format!(
        r#"{{ "name": "constant.numeric.roman.sarmata", "match": {} }}"#,
        json(r"(?<![\p{L}\p{N}])M{0,3}(?:CM|CD|D?C{0,3})(?:XC|XL|L?X{0,3})(?:IX|IV|V?I{0,3})(?![\p{L}\p{N}])(?<=[MDCLXVI])")
    ));
    patterns.push(format!(
        r#"{{ "name": "constant.numeric.sarmata", "match": {} }}"#,
        json(r"(?<![\p{L}\p{N}])\d+(?:[.,]\d+)?(?![\p{L}\p{N}])")
    ));

    let quote = |open: &str, close: &str| {
        format!(
            r##"{{ "name": "string.quoted.sarmata", "begin": {}, "end": {}, "patterns": [ {{ "include": "#wstawka" }} ] }}"##,
            json(open),
            json(close)
        )
    };
    let cytaty = [
        quote("„", "[”“\"]"),
        quote("“", "[”\"]"),
        quote("«", "»"),
        quote("\"", "\""),
    ];

    format!(
        r#"{{
  "$schema": "https://raw.githubusercontent.com/martinring/tmlanguage/master/tmlanguage.json",
  "name": "Sarmata",
  "scopeName": "source.sarmata",
  "fileTypes": ["sar"],
  "patterns": [
    {}
  ],
  "repository": {{
    "cytat": {{ "patterns": [
      {}
    ] }},
    "wstawka": {{
      "name": "meta.interpolation.sarmata",
      "begin": "\\{{",
      "end": "\\}}",
      "beginCaptures": {{ "0": {{ "name": "punctuation.section.interpolation.begin.sarmata" }} }},
      "endCaptures": {{ "0": {{ "name": "punctuation.section.interpolation.end.sarmata" }} }},
      "patterns": [ {{ "include": "$self" }} ]
    }}
  }}
}}
"#,
        patterns.join(",\n    "),
        cytaty.join(",\n      ")
    )
}

/// Litera znormalizowana we wzorze Vima (tryb `magic`).
fn vim_letter(c: char) -> String {
    match c {
        ' ' => r"\s\+".into(),
        '\\' | '.' | '*' | '[' | ']' | '~' | '^' | '$' | '/' => format!("\\{c}"),
        c => spelling(c).unwrap_or_else(|| c.to_string()),
    }
}

fn vim_alts(forms: Vec<String>) -> String {
    let alts: Vec<String> = longest_first(forms)
        .iter()
        .map(|f| f.chars().map(vim_letter).collect())
        .collect();
    alts.join(r"\|")
}

/// Wzór Vima na całe wyrazy; granicę wyrazu wyznacza `syntax iskeyword`.
fn vim_words(forms: Vec<String>) -> String {
    format!(r"\c\k\@<!\%({}\)\k\@!", vim_alts(forms))
}

/// Zakres TextMate → (nazwa grupy Vima, grupa podświetlenia, do której ją wiążemy).
fn vim_group(scope: &str) -> (&'static str, &'static str) {
    match scope {
        "comment.line.sarmata" => ("sarmataPrzypis", "Comment"),
        "support.function.builtin.sarmata" => ("sarmataWbudowane", "Function"),
        "constant.language.sarmata" => ("sarmataStala", "Constant"),
        "constant.numeric.words.sarmata" => ("sarmataLiczebnik", "Number"),
        "keyword.control.sarmata" => ("sarmataSterowanie", "Statement"),
        "keyword.operator.sarmata" => ("sarmataOperator", "Operator"),
        "keyword.other.sarmata" => ("sarmataSlowo", "Keyword"),
        "storage.type.sarmata" => ("sarmataRod", "Type"),
        "support.function.verb.sarmata" => ("sarmataCzasownik", "Function"),
        other => panic!("zakres {other} nie ma grupy w Vimie"),
    }
}

/// Plik `syntax/sarmata.vim` dla Vima y Neovima.
///
/// W Vimie przy równym początku wygrywa wzór zdefiniowany później, w TextMate wcześniejszy,
/// stąd kolejność odwrócona względem `tm_language`.
pub fn vim_syntax() -> String {
    let mut matches: Vec<(&str, String)> = vec![
        (
            "sarmataRzymska",
            r"\C\k\@<!M\{0,3}\%(CM\|CD\|D\=C\{0,3}\)\%(XC\|XL\|L\=X\{0,3}\)\%(IX\|IV\|V\=I\{0,3}\)\k\@![MDCLXVI]\@<=".into(),
        ),
        ("sarmataLiczba", r"\k\@<!\d\+\%([.,]\d\+\)\=\k\@!".into()),
    ];
    let mut groups: Vec<_> = scoped_words().into_iter().collect();
    groups.reverse();
    for (scope, forms) in groups {
        matches.push((vim_group(scope).0, vim_words(forms)));
    }
    matches.push((
        vim_group("support.function.builtin.sarmata").0,
        vim_words(builtins()),
    ));

    let mut out = String::from(
        "\" Vim syntax file\n\
         \" Language: Sarmata\n\
         \" Wygenerowany przez `sarmata gramatyka-vim`; nie poprawiaj ręcznie.\n\
         \n\
         if exists('b:current_syntax')\n  finish\nendif\n\
         \n\
         let s:cpo_save = &cpo\nset cpo&vim\n\
         \n\
         syntax iskeyword @,48-57,192-255\n\
         syntax sync fromstart\n\n",
    );
    let mut names: Vec<&str> = Vec::new();
    for (name, pat) in &matches {
        out.push_str(&format!("syntax match {name} /{pat}/\n"));
        names.push(name);
    }
    let comment = vim_group("comment.line.sarmata").0;
    out.push_str(&format!(
        "syntax match {comment} /^\\s*\\%({}\\)\\k\\@!.*$\\c/\n",
        vim_alts(comment_starters())
    ));
    names.push(comment);

    out.push_str(
        "\nsyntax region sarmataWstawka matchgroup=sarmataWstawkaZnak start=/{/ end=/}/ \
         contained contains=@sarmataWszystko\n",
    );
    for (open, close) in [("„", "[”“\"]"), ("“", "[”\"]"), ("«", "»"), ("\"", "\"")] {
        out.push_str(&format!(
            "syntax region sarmataCytat start=/{open}/ end=/{close}/ contains=sarmataWstawka\n"
        ));
    }
    names.push("sarmataCytat");
    out.push_str(&format!(
        "syntax cluster sarmataWszystko contains={}\n\n",
        names.join(",")
    ));

    let mut links: Vec<(&str, &str)> = scoped_words()
        .keys()
        .chain(["comment.line.sarmata", "support.function.builtin.sarmata"].iter())
        .map(|s| vim_group(s))
        .collect();
    links.extend([
        ("sarmataRzymska", "Number"),
        ("sarmataLiczba", "Number"),
        ("sarmataCytat", "String"),
        ("sarmataWstawkaZnak", "Special"),
    ]);
    links.sort();
    links.dedup();
    for (group, target) in links {
        out.push_str(&format!("highlight default link {group} {target}\n"));
    }
    out.push_str("\nlet b:current_syntax = 'sarmata'\n\nlet &cpo = s:cpo_save\nunlet s:cpo_save\n");
    out
}

fn json(s: &str) -> String {
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

#[cfg(test)]
mod tests {
    #[test]
    fn edytor_ma_aktualna_gramatyke() {
        let path = concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/edytory/vscode/syntaxes/sarmata.tmLanguage.json"
        );
        let saved = std::fs::read_to_string(path).unwrap_or_default();
        assert!(
            saved == super::tm_language(),
            "Gramatyka w edytory/vscode jest nieaktualna. Odśwież ją: \
             cargo run -- gramatyka > edytory/vscode/syntaxes/sarmata.tmLanguage.json"
        );
    }

    #[test]
    fn vim_ma_aktualna_skladnie() {
        let path = concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/edytory/vim/syntax/sarmata.vim"
        );
        let saved = std::fs::read_to_string(path).unwrap_or_default();
        assert!(
            saved == super::vim_syntax(),
            "Składnia w edytory/vim jest nieaktualna. Odśwież ją: \
             cargo run -- gramatyka-vim > edytory/vim/syntax/sarmata.vim"
        );
    }
}
