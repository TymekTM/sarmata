//! Skryba — kompilator języka Sarmata.

mod ast;
mod codegen;
mod error;
mod gramatyka;
mod lexer;
mod parser;
mod powolania;
mod text;
mod words;

use std::io::{BufRead, IsTerminal, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, ExitCode, Stdio};

const POMOC: &str = "\
Sarmata — ięzyk progrämowániá ſtárą polſzczyzną piſány.

Vżycie:
  sarmata <piſmo.sar> [-o <wyiśćie>]   ſkompiluy do pliku wykonywálnego
  sarmata uruchom <piſmo.sar> [ſłowá]  ſkompiluy i od rázu vruchom
  sarmata przekład <piſmo.sar>         pokaż przekład ná C++, zdánie po zdániu
  sarmata cpp <piſmo.sar>              pokaż cáły C++, z biegiem włącznie
  sarmata rozmowa                      rozmawiay ze ſkrybą wierſz po wierſzu
  sarmata gramatyka                    wypiſz gramátykę TextMate dla edytorów
  sarmata gramatyka-vim                wypiſz ſkłádnię dla Vimá y Neovimá
  sarmata pomoc                        to obwieſzczenie

Kompilátor C++ bierze ſię ze zmienney CXX, á ieſli téy nié má — spośród «c++», «g++», «clang++».
";

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    match run(&args) {
        Ok(code) => code,
        Err(msg) => {
            eprint!("{msg}");
            if !msg.ends_with('\n') {
                eprintln!();
            }
            ExitCode::FAILURE
        }
    }
}

fn run(args: &[String]) -> Result<ExitCode, String> {
    let src_arg = || {
        args.get(1)
            .map(Path::new)
            .ok_or("Którego piſmá? Podaj ścieżkę.")
    };
    match args.first().map(String::as_str) {
        None | Some("pomoc" | "-h" | "--help" | "--pomoc") => {
            print!("{POMOC}");
            Ok(ExitCode::SUCCESS)
        }
        Some("cpp" | "c++" | "c") => {
            // Cały C++ (bieg i pismo), a nad każdym zdaniem pisma ono samo w komentarzu.
            print!("{}", translate_file(src_arg()?, true)?);
            Ok(ExitCode::SUCCESS)
        }
        Some("przekład" | "przeklad" | "przekłád") => {
            let c = translate_file(src_arg()?, true)?;
            let (_, program) = c
                .split_once(codegen::PROGRAM_MARK)
                .expect("znacznik piſmá w przekłádzie");
            print!("{}", program.trim_start());
            Ok(ExitCode::SUCCESS)
        }
        Some("gramatyka" | "gramatyka-vscode") => {
            print!("{}", gramatyka::tm_language());
            Ok(ExitCode::SUCCESS)
        }
        Some("gramatyka-vim") => {
            print!("{}", gramatyka::vim_syntax());
            Ok(ExitCode::SUCCESS)
        }
        Some("rozmowa") => rozmowa(),
        Some("uruchom") => {
            let c = translate_file(src_arg()?, false)?;
            let exe = temp_path("");
            cc(&c, &exe, "-O2")?;
            let status = Command::new(&exe)
                .args(&args[2..])
                .status()
                .map_err(|e| format!("Nie vdáło ſię vruchomić prográmu: {e}"))?;
            let _ = std::fs::remove_file(&exe);
            Ok(ExitCode::from(exit_code(status)))
        }
        Some(_) => {
            // «-o wyjście» może stać przed pismem albo po nim.
            let o = args.iter().position(|a| a == "-o");
            let src = args
                .iter()
                .enumerate()
                .find(|&(i, _)| o.is_none_or(|o| i != o && i != o + 1))
                .map(|(_, a)| a.as_str())
                .ok_or("Którego piſmá? Podaj ścieżkę.")?;
            let out = match o {
                Some(i) => PathBuf::from(
                    args.get(i + 1)
                        .ok_or("Po «-o» podaj miano pliku wyiśćiowego.")?,
                ),
                None => PathBuf::from(Path::new(src).file_stem().ok_or("Dźiwne miano piſmá.")?),
            };
            if same_file(&out, Path::new(src)) {
                return Err(format!(
                    "Prográm nádpiſáłby piſmo „{}”. Podaj inne miano przez «-o».",
                    out.display()
                ));
            }
            cc(&translate_file(Path::new(src), false)?, &out, "-O2")?;
            eprintln!("Skrybá ſkończył. Prográm ſpiſány do „{}”.", out.display());
            Ok(ExitCode::SUCCESS)
        }
    }
}

/// Czy `a` i `b` to jeden plik (`b` istnieje; `a` może jeszcze nie istnieć).
fn same_file(a: &Path, b: &Path) -> bool {
    match (a.canonicalize(), b.canonicalize()) {
        (Ok(x), Ok(y)) => x == y,
        _ => false,
    }
}

/// Kod wyjścia programu. Program zabity sygnałem (SIGSEGV, SIGFPE…) wychodzi bez słowa,
/// więc obwieszczamy, co go zabiło, i zwracamy 128 + numer sygnału, jak czyni powłoka.
fn exit_code(status: std::process::ExitStatus) -> u8 {
    if let Some(code) = status.code() {
        #[cfg(windows)]
        if let Some(sig) = sygnal_z_kodu(code) {
            eprintln!("{}", signal_msg(sig));
            return (128 + sig) as u8;
        }
        return code as u8;
    }
    #[cfg(unix)]
    {
        use std::os::unix::process::ExitStatusExt;
        if let Some(sig) = status.signal() {
            eprintln!("{}", signal_msg(sig));
            return (128 + sig) as u8;
        }
    }
    1
}

/// Na Windows żywiołowe zgony (cudy NTSTATUS-u 0xC0000…) wychodzą iákoby zwykłym
/// kodem, á przecie powłoki tam 128 y sygnału nie znaią. Rozpoznayemy i tedy,
/// by ſkryba y tu obwieſzczał, co program zabiło.
#[cfg(windows)]
fn sygnal_z_kodu(code: i32) -> Option<i32> {
    match code as u32 {
        0xC0000005 => Some(11), // ſięgnięto w pámięć cudzą
        0xC00000FD => Some(11), // ſtoſ ſię przepełnił
        0xC0000094 => Some(8),  // dzielenie przez zero
        0xC0000095 => Some(8),  // ráchunek ſię przepełnił
        0x40000015 => Some(6),  // prázerwány
        _ => None,
    }
}

fn signal_msg(sig: i32) -> String {
    let why = match sig {
        11 => {
            "przepełnił ſię ſtos álbo ſięgnięto w pámięć cudzą (SIGSEGV); może vczynek woła ſám śiebie bez końcá"
        }
        8 => "błąd rachunku (SIGFPE)",
        6 => "przerwány (SIGABRT)",
        9 => "zábity (SIGKILL)",
        _ => "zábity ſygnáłem",
    };
    format!("Prográm pádł: {why}. Sygnáł {sig}.")
}

fn translate_file(path: &Path, przeklad: bool) -> Result<String, String> {
    let src = std::fs::read_to_string(path)
        .map_err(|e| format!("Piſmá „{}” odczytáć nie ſpoſób: {e}", path.display()))?;
    translate(path, path.display().to_string(), src, przeklad)
}

/// `przeklad` dokłada nad każdym zdaniem w C++ to zdanie z pisma.
fn translate(path: &Path, shown: String, src: String, przeklad: bool) -> Result<String, String> {
    let (toks, pisma) = powolania::zbierz(path, shown, src)?;
    let prog = parser::Parser::new(toks)
        .parse_program()
        .map_err(|e| error::render(&e, &pisma))?;
    let (miana, zrodla): (Vec<String>, Vec<String>) =
        pisma.into_iter().map(|p| (p.shown, p.src)).unzip();
    Ok(codegen::generate(
        &prog,
        &miana,
        przeklad.then_some(zrodla.as_slice()),
    ))
}

fn temp_path(ext: &str) -> PathBuf {
    use std::sync::atomic::{AtomicUsize, Ordering};
    static N: AtomicUsize = AtomicUsize::new(0);
    let n = N.fetch_add(1, Ordering::Relaxed);
    std::env::temp_dir().join(format!("sarmata_{}_{n}{ext}", std::process::id()))
}

/// Oddaje C++ kowalowi (kompilatorowi C++) i każe wykuć program `out`.
fn cc(c: &str, out: &Path, opt: &str) -> Result<(), String> {
    let cfile = temp_path(".cpp");
    std::fs::write(&cfile, c).map_err(|e| format!("Nie vdáło ſię zápiſáć brudnopiſu: {e}"))?;
    let cc = znajdz_kowala();
    let result = Command::new(&cc)
        .args(["-std=c++20", opt, "-w", "-o"])
        .arg(out)
        .arg(&cfile)
        .arg("-lm")
        .output();
    let _ = std::fs::remove_file(&cfile);
    let output = result.map_err(|e| {
        format!("Kowálá (kompilátorá C++, «{cc}») nie názleźiono: {e}\nZáinſtáluy g++ álbo clang++.")
    })?;
    if !output.status.success() {
        return Err(format!(
            "Kowál (kompilátor C++) odmówił roboty. To grzech ſkryby, nie Wáſzmośći — zgłoś go, proſzę.\n{}",
            String::from_utf8_lossy(&output.stderr)
        ));
    }
    Ok(())
}

/// Ostatnie słowa każdego pisma w rozmowie. Gdy ich brak, program skończył się sam
/// (przez «Zakończ.») — wtedy kończy się i rozmowa, bo każde dalsze zdanie i tak by
/// przepadło: pismo od nowa puszczane stawałoby zawsze na tym samym «Zakończ.».
const KONIEC_ROZMOWY: &str = "✠ koniec piſmá w rozmowie ✠\n";

/// Który kowál: ze zmienney CXX, á jąli nié — pierwszy z żywych («c++», «g++», «clang++»),
/// á ná koniec z znanych kowalń, gdzie MinGW á Clang na Windows míeſkaią.
fn znajdz_kowala() -> String {
    if let Ok(cc) = std::env::var("CXX") {
        if !cc.trim().is_empty() {
            return cc;
        }
    }
    for imie in ["c++", "g++", "clang++"] {
        if Command::new(imie).arg("--version").output().is_ok() {
            return imie.to_string();
        }
    }
    for kowal in znane_kowalnie() {
        if Command::new(&kowal).arg("--version").output().is_ok() {
            return kowal;
        }
    }
    "c++".to_string()
}

/// Znane kowalnie (Windows): instalacya wingeta (WinLibs), MinGW á LLVM — po ścieżce,
 /// by stáre powłoki ze ſtarym PATH też kować umiały.
fn znane_kowalnie() -> Vec<String> {
    let mut kowalnie = Vec::new();
    if let Ok(local) = std::env::var("LOCALAPPDATA") {
        let pakiety = Path::new(&local).join("Microsoft/WinGet/Packages");
        let mut znalezieni: Vec<_> = std::fs::read_dir(&pakiety)
            .into_iter()
            .flatten()
            .filter_map(|e| e.ok())
            .map(|e| e.path())
            .filter(|p| {
                p.file_name()
                    .is_some_and(|n| n.to_string_lossy().starts_with("BrechtSanders.WinLibs"))
            })
            .collect();
        znalezieni.sort();
        for pakiet in znalezieni {
            kowalnie.push(pakiet.join("mingw64/bin/g++.exe").to_string_lossy().into_owned());
        }
    }
    for sciezka in [
        r"C:\mingw64\bin\g++.exe",
        r"C:\msys64\ucrt64\bin\g++.exe",
        r"C:\msys64\mingw64\bin\g++.exe",
        r"C:\Program Files\LLVM\bin\clang++.exe",
    ] {
        kowalnie.push(sciezka.to_string());
    }
    kowalnie
}

/// Rozmowa ze skrybą: każde zdanie dopisuje się do pisma, całość kompiluje się
/// od nowa i pokazuje się tylko to, co przybyło. Zdanie, które zgrzeszyło, przepada.
fn rozmowa() -> Result<ExitCode, String> {
    let tty = std::io::stdin().is_terminal();
    if tty {
        eprintln!(
            "Skrybá ſłucha. Piſz zdánia; blok po dwukropku kończy pusty wierſz. «Amen.» kończy rozmowę."
        );
    }
    let cwd = std::env::current_dir()
        .unwrap_or_default()
        .join("rozmowa.sar");
    let exe = temp_path("");
    let mut history = String::new();
    let mut shown = 0usize;
    let mut chunk = String::new();
    let mut block = false;
    let mut lines = std::io::stdin().lock().lines();
    loop {
        if tty {
            eprint!("{}", if chunk.is_empty() { "✠ " } else { "… " });
            let _ = std::io::stderr().flush();
        }
        let Some(Ok(line)) = lines.next() else { break };
        let t = line.trim();
        if chunk.is_empty() {
            if t.is_empty() {
                continue;
            }
            if words::keyword(&text::normalize(t.trim_end_matches(['.', '!'])))
                == Some(words::Kw::Amen)
            {
                break;
            }
        }
        if !t.is_empty() {
            chunk.push_str(&line);
            chunk.push('\n');
            if t.ends_with(':') {
                block = true;
            }
            if block {
                continue;
            }
        }
        block = false;
        if chunk.trim().is_empty() {
            chunk.clear();
            continue;
        }
        let pismo = format!(
            "{history}{chunk}\nObwieść „{}”.\nAmen.\n",
            KONIEC_ROZMOWY.trim_end()
        );
        let built =
            translate(&cwd, "rozmowa".into(), pismo, false).and_then(|c| cc(&c, &exe, "-O0"));
        if let Err(msg) = built {
            eprint!("{msg}");
            if !msg.ends_with('\n') {
                eprintln!();
            }
            chunk.clear();
            continue;
        }
        let out = Command::new(&exe)
            .stdin(Stdio::null())
            .output()
            .map_err(|e| format!("Nie vdáło ſię vruchomić prográmu: {e}"))?;
        let mut nowe = out.stdout.get(shown..).unwrap_or(&[]);
        let doszedl = nowe.ends_with(KONIEC_ROZMOWY.as_bytes());
        if doszedl {
            nowe = &nowe[..nowe.len() - KONIEC_ROZMOWY.len()];
        }
        let stdout = std::io::stdout();
        let mut so = stdout.lock();
        let _ = so.write_all(nowe);
        let _ = so.flush();
        if out.status.success() {
            if !doszedl {
                break;
            }
            history.push_str(&chunk);
            shown = out.stdout.len() - KONIEC_ROZMOWY.len();
        } else {
            let _ = std::io::stderr().write_all(&out.stderr);
            #[cfg(unix)]
            {
                use std::os::unix::process::ExitStatusExt;
                if let Some(sig) = out.status.signal() {
                    eprintln!("{}", signal_msg(sig));
                }
            }
            #[cfg(windows)]
            if let Some(sig) = out.status.code().and_then(sygnal_z_kodu) {
                eprintln!("{}", signal_msg(sig));
            }
            if tty {
                eprintln!("(To zdánie przepádá — piſmo zoſtáie, iákie było.)");
            }
        }
        chunk.clear();
    }
    let _ = std::fs::remove_file(&exe);
    Ok(ExitCode::SUCCESS)
}
