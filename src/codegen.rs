//! Przekład drzewa na język C++. Bieg (runtime) dokleja się na początku.

use std::collections::HashMap;
use std::fmt::Write;

use crate::ast::*;

const RUNTIME: &str = include_str!("../runtime/sarmata.cpp");
const TABLES_MARK: &str = "/*@@TABLICE@@*/";

/// Początek pisma Waszmości w wydanym C++ — po nim nie ma już biegu.
pub const PROGRAM_MARK: &str = "\n/* ─────────── pismo Waszmości ─────────── */\n";

/// `pisma` to miana pism (główne i powołane księgi) do obwieszczeń grzechów biegu.
/// `zrodla`, jeśli podane, to treści tych pism: wtedy nad każdym zdaniem w C++ staje
/// w komentarzu zdanie z pisma (przekład).
pub fn generate(prog: &Program, pisma: &[String], zrodla: Option<&[String]>) -> String {
    let mut g = Gen {
        prog,
        lits: Vec::new(),
        lit_ids: HashMap::new(),
        tmp: 0,
        rody: rod_classes(prog),
        zrodla: zrodla.map(|z| z.iter().map(|s| s.lines().collect()).collect()),
        self_rod: None,
        metody: method_names(prog),
    };

    let mut funcs = String::new();
    for f in &prog.funcs {
        g.function(&mut funcs, f);
    }
    let mut main = String::new();
    g.block(&mut main, &prog.main, 2);

    let mut out = String::new();
    let (head, tail) = RUNTIME
        .split_once(TABLES_MARK)
        .expect("znacznik tablic w biegu");
    out.push_str(head);
    out.push_str(&g.tables());
    let _ = writeln!(
        out,
        "inline constexpr int SW_WIERSZE_PISMA = {};\ninline constexpr std::string_view sw_pisma[] = {{{}}};",
        crate::error::WIERSZE_PISMA,
        pisma
            .iter()
            .map(|p| c_string(p))
            .collect::<Vec<_>>()
            .join(", ")
    );
    out.push_str(tail);

    out.push_str(PROGRAM_MARK);
    out.push('\n');
    out.push_str(&g.rod_defs());
    if !g.lits.is_empty() {
        out.push_str("/* piſmá ſtałe */\nstatic const W sw_lit[] = {\n");
        for s in &g.lits {
            let _ = writeln!(out, "    sw_pismo_n({}, {}),", c_string(s), s.len());
        }
        out.push_str("};\n\n");
    }
    for (c, display) in &prog.globals {
        let _ = writeln!(out, "static W {c}; /* {} */", comment(display));
    }
    for s in prog.sigs.iter().filter(|s| s.method.is_none()) {
        let _ = writeln!(out, "W {}({});", s.cname, params_decl(s.arity));
    }
    out.push('\n');
    out.push_str(&funcs);
    out.push_str("int main(int argc, char **argv) {\n    return sw_bieg(argc, argv, [] {\n");
    out.push_str(&main);
    out.push_str("    });\n}\n");
    out
}

/// Klasa C++ dla rodu: miano klasy i miana pól (członków) w porządku pól rodu
/// (najpierw odziedziczone, które są członkami przodka).
struct RodClass {
    class: String,
    members: Vec<String>,
    /// Od którego miejsca zaczynają się pola własne.
    own_from: usize,
    /// Ród ma potomków (klasa nie jest `final`).
    has_children: bool,
}

/// Słowa, których uczynek rodu nie może wziąć na miano metody: słowa kluczowe C++
/// i uczynki, które każdy ród ma po `Rod` i `Rzecz`.
const RESERVED: &[&str] = &[
    "alignas", "alignof", "and", "asm", "auto", "bool", "break", "case", "catch", "char",
    "class", "const", "consteval", "constexpr", "constinit", "continue", "decltype", "default",
    "delete", "do", "double", "else", "enum", "explicit", "export", "extern", "false", "float",
    "for", "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new",
    "noexcept", "not", "nullptr", "operator", "or", "private", "protected", "public",
    "register", "requires", "return", "short", "signed", "sizeof", "static", "struct",
    "switch", "template", "this", "throw", "true", "try", "typedef", "typeid", "typename",
    "union", "unsigned", "using", "virtual", "void", "volatile", "while", "xor", "main",
    "typ", "rodzaj", "prawdziwa", "dlugosc", "wypisz", "kopia", "pola", "pole", "miejsce",
    "sam", "ten", "shared_from_this", "weak_from_this",
];

/// Miana metod C++ dla uczynków rodów: samo miano uczynku, jeśli wolne, inaczej `cname`.
fn method_names(prog: &Program) -> Vec<Option<String>> {
    let mut used: Vec<String> = Vec::new();
    prog.sigs
        .iter()
        .map(|s| {
            s.method?;
            let id = crate::text::ascii_ident(&s.display);
            let ok = !id.is_empty()
                && !id.starts_with(|c: char| c.is_ascii_digit())
                && !id.starts_with("sw_")
                && !RESERVED.contains(&id.as_str())
                && !used.contains(&id);
            let name = if ok { id } else { s.cname.clone() };
            used.push(name.clone());
            Some(name)
        })
        .collect()
}

/// Rody po porządku: przodek zawsze przed potomkiem.
fn rod_order(prog: &Program) -> Vec<usize> {
    fn visit(prog: &Program, r: usize, done: &mut Vec<bool>, out: &mut Vec<usize>) {
        if done[r] {
            return;
        }
        if let Some(p) = prog.rods[r].parent {
            visit(prog, p, done, out);
        }
        done[r] = true;
        out.push(r);
    }
    let mut done = vec![false; prog.rods.len()];
    let mut out = Vec::new();
    for r in 0..prog.rods.len() {
        visit(prog, r, &mut done, &mut out);
    }
    out
}

/// Miana klas i członków dla rodów, bez powtórzeń i bez słów kluczowych C++
/// (członek kończy się na «_», a takiego słowa kluczowego nie ma).
fn rod_classes(prog: &Program) -> Vec<RodClass> {
    let mut classes: Vec<String> = Vec::new();
    let mut out: Vec<Option<RodClass>> = (0..prog.rods.len()).map(|_| None).collect();
    for i in rod_order(prog) {
        let r = &prog.rods[i];
        let mut id = crate::text::ascii_ident(&r.display);
        if let Some(c) = id.get_mut(0..1) {
            c.make_ascii_uppercase();
        }
        let mut class = format!("Rod_{id}");
        if id.is_empty() || classes.contains(&class) {
            class = format!("Rod{i}_{id}");
        }
        classes.push(class.clone());
        // Pola przodka są już członkami jego klasy: potomek ich nie powtarza.
        let mut members: Vec<String> = match r.parent {
            Some(p) => out[p].as_ref().unwrap().members.clone(),
            None => Vec::new(),
        };
        let own_from = members.len();
        for (k, &f) in r.fields.iter().enumerate().skip(own_from) {
            let id = crate::text::ascii_ident(&prog.fields[f]);
            let mut m = format!("{id}_");
            if id.is_empty() || members.contains(&m) {
                m = format!("{id}_{k}_");
            }
            members.push(m);
        }
        let has_children = prog.rods.iter().any(|c| c.parent == Some(i));
        out[i] = Some(RodClass {
            class,
            members,
            own_from,
            has_children,
        });
    }
    out.into_iter().map(Option::unwrap).collect()
}

/// Ciało uczynku używa miana `name` (całego słowa, nie kawałka dłuższego miana).
fn uses_name(body: &str, name: &str) -> bool {
    let ident = |c: char| c.is_ascii_alphanumeric() || c == '_';
    body.match_indices(name).any(|(i, _)| {
        let before = body[..i].chars().next_back();
        let after = body[i + name.len()..].chars().next();
        !before.is_some_and(ident) && !after.is_some_and(ident)
    })
}

/// Nagłówek C++ pętli `od a do b co st` (bez klamry). Krok czyni się tylko, gdy zostało doń
/// miejsca, by u granicy liczby („do 9223372036854775807”) licznik nie przewinął się na
/// ujemne i pętla nie kręciła się bez końca.
fn range_for(k: &str, ok: &str, a: &str, b: &str, st: &str) -> String {
    let u = |x: &str| format!("static_cast<unsigned long long>({x})");
    let (ub, uk, ust) = (u(b), u(k), u(st));
    format!(
        "for (long long {k} = {a}, {ok} = {st} > 0 ? {a} <= {b} : {a} >= {b}; {ok}; \
         {ok} = {st} > 0 ? {ub} - {uk} >= {ust} : {uk} - {ub} >= 0ULL - {ust}, \
         {k} = {ok} ? {k} + {st} : {k})"
    )
}

fn comment(s: &str) -> String {
    s.replace("*/", "* /")
}

fn params_decl(arity: usize) -> String {
    vec!["W"; arity].join(", ")
}

fn c_string(s: &str) -> String {
    let mut out = String::from("\"");
    for b in s.bytes() {
        match b {
            b'"' => out.push_str("\\\""),
            b'\\' => out.push_str("\\\\"),
            b'?' => out.push_str("\\?"),
            0x20..=0x7e => out.push(b as char),
            _ => {
                let _ = write!(out, "\\{:03o}", b);
            }
        }
    }
    out.push('"');
    out
}

struct Gen<'a> {
    prog: &'a Program,
    lits: Vec<String>,
    lit_ids: HashMap<String, usize>,
    tmp: usize,
    rody: Vec<RodClass>,
    zrodla: Option<Vec<Vec<&'a str>>>,
    /// Ród, którego uczynek właśnie się przekłada (wtedy `ten` to `this`).
    self_rod: Option<usize>,
    /// Miano metody C++ dla każdego uczynku rodu (wedle `Program::sigs`).
    metody: Vec<Option<String>>,
}

/// Miejsce rozłożone na: przygotowanie, odczyt i wzór zapisu (`@@` = nowa wartość).
struct PlaceCode {
    prelude: Vec<String>,
    get: String,
    set: String,
}

impl Gen<'_> {
    fn tables(&self) -> String {
        let nazwy: Vec<String> = self.prog.fields.iter().map(|f| c_string(f)).collect();
        format!(
            "/* miana pól we wszystkich rodach */\ninline constexpr std::string_view sw_pole_nazwy[] = {{{}}};\n",
            if nazwy.is_empty() {
                "\"\"".to_string()
            } else {
                nazwy.join(", ")
            }
        )
    }

    /// Każdy ród to klasa pochodna abstrakcyjnego `Rod`: pola są jej członkami, a uczynki
    /// wirtualne (miano, spis pól, dostęp do pola, kopia) nadpisuje po swojemu.
    fn rod_defs(&self) -> String {
        let mut s = String::new();
        for i in rod_order(self.prog) {
            let r = &self.prog.rods[i];
            let c = &self.rody[i];
            let cl = &c.class;
            let n = r.fields.len();
            let base = r.parent.map_or("Rod", |p| self.rody[p].class.as_str());
            let fin = if c.has_children { "" } else { " final" };
            match r.parent {
                Some(p) => {
                    let _ = writeln!(
                        s,
                        "/* ród „{}” z rodu „{}” */",
                        comment(&r.display),
                        comment(&self.prog.rods[p].display)
                    );
                }
                None => {
                    let _ = writeln!(s, "/* ród „{}” */", comment(&r.display));
                }
            }
            let _ = writeln!(s, "class {cl}{fin} : public {base} {{
public:");
            for (m, &f) in c.members.iter().zip(&r.fields).skip(c.own_from) {
                let _ = writeln!(s, "    W {m}; /* {} */", comment(&self.prog.fields[f]));
            }
            if c.members.len() > c.own_from {
                s.push('\n');
            }
            let _ = writeln!(
                s,
                "    std::string_view rodzaj() const noexcept override {{ return {}; }}",
                c_string(&r.display)
            );
            // Potomek bez własnych pól ma te same pola co przodek: spis i dostęp dziedziczy.
            let own = r.parent.is_none() || c.members.len() > c.own_from;
            if own {
                let _ = writeln!(
                    s,
                    "    std::span<const int> pola() const noexcept override {{ return numery_pol; }}"
                );
            }
            if own && n > 0 {
                s.push_str("    W &pole(std::size_t miejsce) override {\n        switch (miejsce) {\n");
                for (k, m) in c.members.iter().enumerate() {
                    if k + 1 < n {
                        let _ = writeln!(s, "        case {k}: return {m};");
                    } else {
                        let _ = writeln!(s, "        default: return {m};");
                    }
                }
                s.push_str("        }\n    }\n");
            }
            if !r.abstract_ {
                let _ = writeln!(
                    s,
                    "    std::shared_ptr<Rzecz> kopia() const override {{ return std::make_shared<{cl}>(*this); }}"
                );
            }
            // Uczynki rodu: wirtualne tam, gdzie je spisano najpierw, nadpisane u potomków.
            let mut first = true;
            for f in self.prog.funcs.iter().filter(|f| f.owner == Some(i)) {
                let sig = &self.prog.sigs[f.index];
                let root = sig.method.unwrap();
                let name = self.metody[f.index].as_ref().unwrap();
                let params = params_decl(sig.arity - 1);
                let decl = if root != i {
                    if f.abstract_ {
                        format!("W {name}({params}) override = 0;")
                    } else {
                        format!("W {name}({params}) override;")
                    }
                } else if f.abstract_ {
                    format!("virtual W {name}({params}) = 0;")
                } else if self.prog.funcs.iter().any(|g| g.index == f.index && g.owner != f.owner) {
                    // Wirtualny ieno wtedy, gdy któryś potomek go nadpisuje.
                    format!("virtual W {name}({params});")
                } else {
                    format!("W {name}({params});")
                };
                if first {
                    s.push_str("\n    /* uczynki rodu */\n");
                    first = false;
                }
                let _ = writeln!(s, "    {decl} /* {} */", comment(&sig.display));
            }
            if own {
                let ids: Vec<String> = r.fields.iter().map(|f| f.to_string()).collect();
                let _ = writeln!(
                    s,
                    "\nprivate:\n    static constexpr std::array<int, {n}> numery_pol{{{}}};",
                    ids.join(", ")
                );
            }
            s.push_str("};\n\n");
        }
        s
    }

    /// Członek klasy dla pola `f`, jeśli to pole samego rodu w jego uczynku.
    fn own_member(&self, o: &Expr, f: usize) -> Option<String> {
        let r = self.self_rod?;
        if !matches!(o, Expr::Var(c) if c == crate::parser::SELF_CNAME) {
            return None;
        }
        let k = self.prog.rods[r].fields.iter().position(|&x| x == f)?;
        Some(self.rody[r].members[k].clone())
    }

    /// Ród `r` to `anc` albo jego potomek.
    fn descends(&self, mut r: usize, anc: usize) -> bool {
        loop {
            if r == anc {
                return true;
            }
            match self.prog.rods[r].parent {
                Some(p) => r = p,
                None => return false,
            }
        }
    }

    fn lit(&mut self, s: &str) -> String {
        let id = match self.lit_ids.get(s) {
            Some(&i) => i,
            None => {
                self.lits.push(s.to_string());
                self.lit_ids.insert(s.to_string(), self.lits.len() - 1);
                self.lits.len() - 1
            }
        };
        format!("sw_lit[{id}]")
    }

    fn fresh(&mut self) -> String {
        self.tmp += 1;
        format!("_t{}", self.tmp)
    }

    fn function(&mut self, out: &mut String, f: &FuncDef) {
        if f.abstract_ {
            return;
        }
        let sig = &self.prog.sigs[f.index];
        let head = match f.owner {
            Some(o) => {
                let _ = writeln!(
                    out,
                    "/* uczynek „{}” rodu „{}” */",
                    comment(&sig.display),
                    comment(&self.prog.rods[o].display)
                );
                format!(
                    "{}::{}",
                    self.rody[o].class,
                    self.metody[f.index].as_ref().unwrap()
                )
            }
            None => {
                let _ = writeln!(out, "/* uczynek „{}” */", comment(&sig.display));
                sig.cname.clone()
            }
        };
        let mut body = String::new();
        self.self_rod = f.owner;
        self.block(&mut body, &f.body, 1);
        self.self_rod = None;
        let params: Vec<String> = f
            .params
            .iter()
            .map(|p| {
                if uses_name(&body, p) {
                    format!("W {p}")
                } else {
                    format!("[[maybe_unused]] W {p}")
                }
            })
            .collect();
        let _ = writeln!(out, "W {head}({}) {{", params.join(", "));
        if f.owner.is_some() && uses_name(&body, crate::parser::SELF_CNAME) {
            let _ = writeln!(out, "    W {} = sam();", crate::parser::SELF_CNAME);
        }
        for (c, display) in &f.locals {
            let _ = writeln!(out, "    W {c}; /* {} */", comment(display));
        }
        out.push_str(&body);
        let returns = f
            .body
            .iter()
            .rev()
            .find(|s| !matches!(s, Stmt::Mark(..)))
            .is_some_and(|s| matches!(s, Stmt::Return(_)));
        if !returns {
            out.push_str("    return W{};\n");
        }
        out.push_str("}\n\n");
    }

    fn block(&mut self, out: &mut String, stmts: &[Stmt], depth: usize) {
        for s in stmts {
            self.stmt(out, s, depth);
        }
    }

    fn args(&mut self, items: &[Expr]) -> String {
        items
            .iter()
            .map(|e| self.expr(e))
            .collect::<Vec<_>>()
            .join(", ")
    }

    /// Lista inicjująca `{a, b, …}` (std::initializer_list).
    fn array(&mut self, items: &[Expr]) -> String {
        format!("{{{}}}", self.args(items))
    }

    fn expr(&mut self, e: &Expr) -> String {
        match e {
            Expr::Int(n) => format!("sw_liczba({n}LL)"),
            Expr::Float(f) => format!("sw_ulamek({f:?})"),
            Expr::Str(s) => self.lit(s),
            Expr::Interp(parts) => format!("sw_zlacz({})", self.array(parts)),
            Expr::Bool(b) => format!("sw_sad({b})"),
            Expr::Nic => "W{}".to_string(),
            Expr::Var(c) => c.clone(),
            Expr::Bin(op, a, b, l) => {
                let f = match op {
                    BinOp::Add => "sw_dodac",
                    BinOp::Sub => "sw_odjac",
                    BinOp::Mul => "sw_razy",
                    BinOp::Div => "sw_przez",
                    BinOp::Mod => "sw_modulo",
                    BinOp::Pow => "sw_potega",
                    BinOp::Eq => "sw_rowne",
                    BinOp::Ne => "sw_rozne",
                    BinOp::Lt => "sw_mniejsze",
                    BinOp::Gt => "sw_wieksze",
                    BinOp::Le => "sw_niewieksze",
                    BinOp::Ge => "sw_niemniejsze",
                    BinOp::Divisible => "sw_podzielne",
                    BinOp::Contains => "sw_zawiera",
                };
                let (a, b) = (self.expr(a), self.expr(b));
                format!("{f}({a}, {b}, {l})")
            }
            Expr::Un(op, a, l) => {
                let f = match op {
                    UnOp::Neg => "sw_przeciwne",
                    UnOp::Even => "sw_parzyste",
                    UnOp::Odd => "sw_nieparzyste",
                    UnOp::Empty => "sw_puste",
                    UnOp::Positive => "sw_dodatnie",
                    UnOp::Negative => "sw_ujemne",
                    UnOp::Reverse => "sw_wspak",
                    UnOp::Len => "sw_dlugosc",
                    UnOp::Roman => "sw_rzymskie",
                    UnOp::Words => "sw_slownie",
                };
                format!("{f}({}, {l})", self.expr(a))
            }
            Expr::Not(a, _) => format!("sw_sad(!sw_prawdziwe({}))", self.expr(a)),
            Expr::And(a, b, _) => {
                let (a, b) = (self.expr(a), self.expr(b));
                format!("sw_sad(sw_prawdziwe({a}) && sw_prawdziwe({b}))")
            }
            Expr::Or(a, b, _) => {
                let (a, b) = (self.expr(a), self.expr(b));
                format!("sw_sad(sw_prawdziwe({a}) || sw_prawdziwe({b}))")
            }
            Expr::Call(i, args, l) => match self.prog.sigs[*i].method {
                None => format!("{}({})", self.prog.sigs[*i].cname, self.args(args)),
                Some(root) => {
                    let name = self.metody[*i].clone().unwrap();
                    let rest = self.args(&args[1..]);
                    // Uczynek tej samej linii na samym rodzie: zwykłe wołanie metody (`this`).
                    let on_self = matches!(&args[0], Expr::Var(c) if c == crate::parser::SELF_CNAME)
                        && self.self_rod.is_some_and(|r| self.descends(r, root));
                    if on_self {
                        format!("{name}({rest})")
                    } else {
                        let recv = self.expr(&args[0]);
                        let sig = &self.prog.sigs[*i];
                        format!(
                            "sw_ku<{}>({recv}, {}, {}, {l})->{name}({rest})",
                            self.rody[root].class,
                            c_string(&sig.display),
                            c_string(&self.prog.rods[root].display)
                        )
                    }
                }
            },
            Expr::Builtin(f, args, l) if args.is_empty() => format!("{f}({l})"),
            Expr::Builtin(f, args, l) => format!("{f}({}, {l})", self.args(args)),
            Expr::IsType(a, code, _) if *code >= 100 => {
                let a = self.expr(a);
                let cl = &self.rody[(*code - 100) as usize].class;
                format!("sw_jest_rodu<{cl}>({a})")
            }
            Expr::IsType(a, code, _) => format!("sw_jest_typu({}, {code})", self.expr(a)),
            Expr::Dict(pairs, l) => {
                if pairs.is_empty() {
                    "sw_spis_nowy()".to_string()
                } else {
                    let pary: Vec<String> = pairs
                        .iter()
                        .map(|(k, v)| format!("{{{}, {}}}", self.expr(k), self.expr(v)))
                        .collect();
                    format!("sw_spis_z({{{}}}, {l})", pary.join(", "))
                }
            }
            Expr::Comp {
                var,
                src,
                map,
                filter,
                line: l,
            } => self.comprehension(var, src, map.as_deref(), filter.as_deref(), *l),
            Expr::Index(c, i, l) => {
                let (c, i) = (self.expr(c), self.expr(i));
                format!("sw_element({c}, {i}, {l})")
            }
            Expr::Last(c, l) => format!("sw_ostatni({}, {l})", self.expr(c)),
            Expr::Field(o, f, l) => match self.own_member(o, *f) {
                Some(m) => m,
                None => format!("sw_pole({}, {f}, {l})", self.expr(o)),
            },
            Expr::List(items) => {
                if items.is_empty() {
                    "sw_regestr_nowy()".to_string()
                } else {
                    format!("sw_regestr_z({})", self.array(items))
                }
            }
            Expr::Fill(n, x, l) => {
                let (r, k, cnt) = (self.fresh(), self.fresh(), self.fresh());
                let n = self.expr(n);
                let x = self.expr(x);
                format!(
                    "[&] {{ W {r} = sw_regestr_nowy(); long long {cnt} = sw_calk({n}, {l}); \
                     for (long long {k} = 0; {k} < {cnt}; {k}++) sw_wloz({r}, {x}); return {r}; }}()"
                )
            }
            Expr::New(rod, fields, l) => {
                let pary: Vec<String> = fields
                    .iter()
                    .map(|(f, e)| format!("{{{f}, {}}}", self.expr(e)))
                    .collect();
                let cl = &self.rody[*rod].class;
                format!("sw_nowy<{cl}>({{{}}}, {l})", pary.join(", "))
            }
        }
    }

    fn comprehension(
        &mut self,
        var: &str,
        src: &CompSrc,
        map: Option<&Expr>,
        filter: Option<&Expr>,
        l: usize,
    ) -> String {
        let r = self.fresh();
        let head = match src {
            CompSrc::Each(coll) => {
                let (c, k) = (self.fresh(), self.fresh());
                let ce = self.expr(coll);
                format!(
                    "W {c} = {ce}; for (long long {k} = 0; {k} < sw_iter_dl({c}, {l}); {k}++) {{ {var} = sw_iter_el({c}, {k}, {l});"
                )
            }
            CompSrc::Range(from, to, step) => {
                let (a, b, st, k) = (self.fresh(), self.fresh(), self.fresh(), self.fresh());
                let fe = self.expr(from);
                let te = self.expr(to);
                let se = match step {
                    Some(s) => format!("sw_calk({}, {l})", self.expr(s)),
                    None => match (&**from, &**to) {
                        (Expr::Int(x), Expr::Int(y)) if x > y => "-1".to_string(),
                        _ => "1".to_string(),
                    },
                };
                format!(
                    "long long {a} = sw_calk({fe}, {l}), {b} = sw_calk({te}, {l}), {st} = {se}; \
                     if ({st} == 0) sw_grzech({l}, \"Krok równy zeru — regestr nie miałby końcá.\"); \
                     {} {{ {var} = sw_liczba({k});",
                    range_for(&k, &self.fresh(), &a, &b, &st)
                )
            }
        };
        let item = map.map_or_else(|| var.to_string(), |m| self.expr(m));
        let put = match filter {
            Some(f) => format!(
                "if (sw_prawdziwe({})) sw_wloz({r}, {item});",
                self.expr(f)
            ),
            None => format!("sw_wloz({r}, {item});"),
        };
        format!("[&] {{ W {r} = sw_regestr_nowy(); {head} {put} }} return {r}; }}()")
    }

    /// Zdanie z pisma w komentarzu nad jego przekładem.
    fn mark(&self, out: &mut String, ind: &str, first: usize, last: usize) {
        let Some(zrodla) = &self.zrodla else {
            return;
        };
        let w = crate::error::WIERSZE_PISMA;
        let (id, a, b) = (first / w, first % w, last % w);
        let Some(lines) = zrodla.get(id) else {
            return;
        };
        let text: Vec<&str> = (a.max(1)..=b.max(a))
            .filter_map(|i| lines.get(i - 1))
            .map(|s| s.trim())
            .filter(|s| !s.is_empty())
            .collect();
        if !text.is_empty() {
            let _ = writeln!(out, "{ind}/* {} */", comment(&text.join(" ")));
        }
    }


    fn place(&mut self, p: &Place) -> PlaceCode {
        match p {
            Place::Var(c) => PlaceCode {
                prelude: vec![],
                get: c.clone(),
                set: format!("{c} = @@;"),
            },
            Place::Index(c, i, l) => {
                let (tc, ti) = (self.fresh(), self.fresh());
                let (ce, ie) = (self.expr(c), self.expr(i));
                PlaceCode {
                    prelude: vec![format!("W {tc} = {ce};"), format!("W {ti} = {ie};")],
                    get: format!("sw_element({tc}, {ti}, {l})"),
                    set: format!("sw_ustaw({tc}, {ti}, @@, {l});"),
                }
            }
            Place::Last(c, l) => {
                let tc = self.fresh();
                let ce = self.expr(c);
                PlaceCode {
                    prelude: vec![format!("W {tc} = {ce};")],
                    get: format!("sw_ostatni({tc}, {l})"),
                    set: format!("sw_ustaw_ostatni({tc}, @@, {l});"),
                }
            }
            Place::Field(o, f, _) if self.own_member(o, *f).is_some() => {
                let m = self.own_member(o, *f).unwrap();
                PlaceCode {
                    prelude: vec![],
                    get: m.clone(),
                    set: format!("{m} = @@;"),
                }
            }
            Place::Field(o, f, l) => {
                let to = self.fresh();
                let oe = self.expr(o);
                PlaceCode {
                    prelude: vec![format!("W {to} = {oe};")],
                    get: format!("sw_pole({to}, {f}, {l})"),
                    set: format!("sw_ustaw_pole({to}, {f}, @@, {l});"),
                }
            }
        }
    }

    fn stmt(&mut self, out: &mut String, s: &Stmt, d: usize) {
        let ind = "    ".repeat(d);
        let line = |out: &mut String, text: &str| {
            out.push_str(&ind);
            out.push_str(text);
            out.push('\n');
        };
        match s {
            Stmt::Assign(p, v) => {
                let pc = self.place(p);
                let v = self.expr(v);
                if pc.prelude.is_empty() {
                    line(out, &pc.set.replace("@@", &v));
                } else {
                    let tv = self.fresh();
                    line(
                        out,
                        &format!(
                            "{{ {}W {tv} = {v}; {} }}",
                            pc.prelude.iter().map(|p| format!("{p} ")).collect::<String>(),
                            pc.set.replace("@@", &tv)
                        ),
                    );
                }
            }
            Stmt::Compound(p, op, v, l) => {
                let f = match op {
                    CompoundOp::Add => "sw_dodac",
                    CompoundOp::Sub => "sw_odjac",
                    CompoundOp::Mul => "sw_razy",
                    CompoundOp::Div => "sw_przez",
                    CompoundOp::Put => "sw_dodaj",
                };
                let pc = self.place(p);
                let v = self.expr(v);
                let tv = self.fresh();
                // Klucza w spisie może jeszcze nie być: wtedy zaczyna się od zera.
                let get = if matches!(p, Place::Index(..)) {
                    format!("sw_zaczatek({}, {tv}, {})", pc.get, *op as i32)
                } else {
                    pc.get
                };
                let newv = format!("{f}({get}, {tv}, {l})");
                line(
                    out,
                    &format!(
                        "{{ {}W {tv} = {v}; {} }}",
                        pc.prelude.iter().map(|p| format!("{p} ")).collect::<String>(),
                        pc.set.replace("@@", &newv)
                    ),
                );
            }
            Stmt::Print(args, nl) => {
                let arr = self.array(args);
                line(out, &format!("sw_obwiesc({arr}, {nl});"));
            }
            Stmt::ReadLine(p, prompt) => {
                let pr = prompt
                    .as_ref()
                    .map_or("W{}".to_string(), |e| self.expr(e));
                let pc = self.place(p);
                let tv = self.fresh();
                line(
                    out,
                    &format!(
                        "{{ {}W {tv} = sw_zapytaj({pr}); {} }}",
                        pc.prelude.iter().map(|p| format!("{p} ")).collect::<String>(),
                        pc.set.replace("@@", &tv)
                    ),
                );
            }
            Stmt::ReadToken(p) => {
                let pc = self.place(p);
                let tv = self.fresh();
                line(
                    out,
                    &format!(
                        "{{ {}W {tv} = sw_wczytaj(); {} }}",
                        pc.prelude.iter().map(|p| format!("{p} ")).collect::<String>(),
                        pc.set.replace("@@", &tv)
                    ),
                );
            }
            Stmt::If(arms, els, _) => {
                for (i, (cond, body)) in arms.iter().enumerate() {
                    let c = self.expr(cond);
                    let kw = if i == 0 { "if" } else { "} else if" };
                    line(out, &format!("{kw} (sw_prawdziwe({c})) {{"));
                    self.block(out, body, d + 1);
                }
                if let Some(body) = els {
                    line(out, "} else {");
                    self.block(out, body, d + 1);
                }
                line(out, "}");
            }
            Stmt::While(cond, body, _) => {
                let c = self.expr(cond);
                line(out, &format!("while (sw_prawdziwe({c})) {{"));
                self.block(out, body, d + 1);
                line(out, "}");
            }
            Stmt::Forever(body) => {
                line(out, "for (;;) {");
                self.block(out, body, d + 1);
                line(out, "}");
            }
            Stmt::ForRange {
                var,
                from,
                to,
                step,
                body,
                line: l,
            } => {
                let (a, b, st, k) = (self.fresh(), self.fresh(), self.fresh(), self.fresh());
                let fe = self.expr(from);
                let te = self.expr(to);
                let se = match step {
                    Some(s) => format!("sw_calk({}, {l})", self.expr(s)),
                    // „od dziesięciu do jednego” liczy wstecz; przy granicach liczonych w biegu
                    // krok jest zawsze +1, by „od 1 do n” przy n = 0 nie czyniło nic.
                    None => match (from, to) {
                        (Expr::Int(x), Expr::Int(y)) if x > y => "-1".to_string(),
                        _ => "1".to_string(),
                    },
                };
                line(
                    out,
                    &format!(
                        "{{ long long {a} = sw_calk({fe}, {l}), {b} = sw_calk({te}, {l}); long long {st} = {se};"
                    ),
                );
                line(
                    out,
                    &format!(
                        "  if ({st} == 0) sw_grzech({l}, \"Krok pętli równy zeru — chodziłbyś w kółko do sądnego dniá.\");"
                    ),
                );
                let ok = self.fresh();
                line(out, &format!("  {} {{", range_for(&k, &ok, &a, &b, &st)));
                line(out, &format!("    {var} = sw_liczba({k});"));
                self.block(out, body, d + 1);
                line(out, "} }");
            }
            Stmt::ForEach {
                var,
                coll,
                body,
                line: l,
            } => {
                let (c, k) = (self.fresh(), self.fresh());
                let ce = self.expr(coll);
                line(out, &format!("{{ W {c} = {ce};"));
                line(
                    out,
                    &format!("  for (long long {k} = 0; {k} < sw_iter_dl({c}, {l}); {k}++) {{"),
                );
                line(out, &format!("    {var} = sw_iter_el({c}, {k}, {l});"));
                self.block(out, body, d + 1);
                line(out, "} }");
            }
            Stmt::Repeat(n, body, l) => {
                let (cnt, k) = (self.fresh(), self.fresh());
                let ne = self.expr(n);
                line(out, &format!("{{ long long {cnt} = sw_calk({ne}, {l});"));
                line(
                    out,
                    &format!("  for (long long {k} = 0; {k} < {cnt}; {k}++) {{"),
                );
                self.block(out, body, d + 1);
                line(out, "} }");
            }
            Stmt::Break => line(out, "break;"),
            Stmt::Continue => line(out, "continue;"),
            Stmt::Return(v) => {
                let v = v.as_ref().map_or("W{}".to_string(), |e| self.expr(e));
                line(out, &format!("return {v};"));
            }
            Stmt::Try {
                body,
                catch_var,
                handler,
                ..
            } => {
                line(out, "try {");
                self.block(out, body, d + 1);
                match catch_var {
                    Some(v) => {
                        line(out, "} catch (const Klatwa &klatwa) {");
                        line(out, &format!("    {v} = klatwa.bieda();"));
                    }
                    None => line(out, "} catch (const Klatwa &) {"),
                }
                if let Some(h) = handler {
                    self.block(out, h, d + 1);
                }
                line(out, "}");
            }
            Stmt::Throw(v, l) => {
                let v = self.expr(v);
                line(out, &format!("sw_rzuc({v}, {l});"));
            }
            Stmt::Exit(v, l) => {
                let v = self.expr(v);
                line(out, &format!("sw_zakoncz({v}, {l});"));
            }
            Stmt::Mark(first, last) => self.mark(out, &ind, *first, *last),
            Stmt::Expr(e) => {
                let e = self.expr(e);
                line(out, &format!("(void){e};"));
            }
            Stmt::Sort {
                coll,
                field,
                desc,
                line: l,
            } => {
                let c = self.expr(coll);
                let f = field.map_or(-1, |f| f as i64);
                line(out, &format!("sw_sortuj({c}, {f}, {desc}, {l});"));
            }
            Stmt::Remove {
                coll,
                index,
                line: l,
            } => {
                let c = self.expr(coll);
                let i = index
                    .as_ref()
                    .map_or("W{}".to_string(), |e| self.expr(e));
                line(out, &format!("sw_usun({c}, {i}, {l});"));
            }
            Stmt::WriteFile {
                content,
                path,
                append,
                bytes,
                line: l,
            } => {
                let c = self.expr(content);
                let p = self.expr(path);
                let f = if *bytes { "sw_zapisz_bajty" } else { "sw_zapisz" };
                line(out, &format!("{f}({c}, {p}, {append}, {l});"));
            }
        }
    }
}
