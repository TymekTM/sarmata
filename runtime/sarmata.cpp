/*
 * Bieg Sarmaty — wklejany przez skrybę na początek każdego programu. Czysty C++20.
 *
 * Wartość programu (W) zna swój rodzaj dopiero w biegu. Liczby, ułamki i sądy mieszka
 * w niej samej; pisma, regestry, spisy i rody dziedziczą po abstrakcyjnej Rzeczy, nadpisują
 * jej uczynki wirtualne i żyją pod sprytnym wskaźnikiem (std::shared_ptr), który sam oddaje
 * pamięć. Pliki i katalogi trzymają strażnicy RAII, grzechy biegu lecą jako wyjątki
 * (Klatwa → Grzech | KlatwaRzucona): łapie je «Spróbuj» (try) albo, na samym końcu, main.
 */
#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

/* ─────────── Windows (MinGW) — braki POSIX-u ─────────── */
#if defined(_WIN32)
#include <direct.h>
#include <fcntl.h>
#include <io.h>

extern "C" {
__declspec(dllimport) int __stdcall SetConsoleOutputCP(unsigned int);
__declspec(dllimport) int __stdcall SetConsoleCP(unsigned int);
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned long);
__declspec(dllimport) int __stdcall GetConsoleMode(void *, unsigned long *);
__declspec(dllimport) int __stdcall SetConsoleMode(void *, unsigned long);
}
#define mkdir(path, mode) _mkdir(path)
#endif

namespace sarmata {

enum class Typ : unsigned char { Nic, Liczba, Ulamek, Sad, Pismo, Regestr, Rod, Spis };

class Rzecz;
class Pismo;
class Regestr;
class Spis;
class Rod;

/* ─────────── wartość ─────────── */

/* Wartość programu: nic, liczba, ułamek, sąd (prawda albo fałsz) albo Rzecz pod wskaźnikiem.
 * Kopia W dzieli Rzecz z oryginałem — tak jak w programie dwa miana mogą znaczyć jeden regestr. */
class W {
public:
    W() noexcept : i_(0) {}
    explicit W(std::shared_ptr<Rzecz> r) noexcept;

    static W liczba(long long i) noexcept {
        W w;
        w.t_ = Typ::Liczba;
        w.i_ = i;
        return w;
    }
    static W ulamek(double f) noexcept {
        W w;
        w.t_ = Typ::Ulamek;
        w.f_ = f;
        return w;
    }
    static W sad(bool b) noexcept {
        W w;
        w.t_ = Typ::Sad;
        w.b_ = b;
        return w;
    }

    Typ typ() const noexcept { return t_; }
    long long i() const noexcept { return i_; }
    double f() const noexcept { return f_; }
    bool b() const noexcept { return b_; }
    bool liczbowa() const noexcept { return t_ == Typ::Liczba || t_ == Typ::Ulamek; }
    double d() const noexcept { return t_ == Typ::Liczba ? static_cast<double>(i_) : f_; }

    Rzecz *rzecz() const noexcept { return r_.get(); }
    const std::shared_ptr<Rzecz> &wskaznik() const noexcept { return r_; }
    Pismo &pismo() const noexcept;
    Regestr &regestr() const noexcept;
    Spis &spis() const noexcept;
    Rod &rod() const noexcept;

private:
    Typ t_ = Typ::Nic;
    union {
        long long i_;
        double f_;
        bool b_;
    };
    std::shared_ptr<Rzecz> r_;
};

/*@@TABLICE@@*/

/* ─────────── składanie kazań ─────────── */

namespace detail {
inline void dopisz(std::string &out, std::string_view s) { out += s; }
template <std::integral I>
    requires(!std::same_as<I, bool> && !std::same_as<I, char>)
void dopisz(std::string &out, I n) {
    out += std::to_string(n);
}
} // namespace detail

/* Kazanie z wzoru: każde «{}» zastępuje kolejna rzecz (szablon o zmiennej liczbie rzeczy). */
template <class... A> std::string sklad(std::string_view wzor, const A &...a) {
    std::string out;
    std::size_t i = 0;
    [[maybe_unused]] auto wstaw = [&](const auto &x) {
        std::size_t k = wzor.find("{}", i);
        out.append(wzor.substr(i, k - i));
        detail::dopisz(out, x);
        i = k + 2;
    };
    (wstaw(a), ...);
    out.append(wzor.substr(i));
    return out;
}

/* ─────────── rzeczy ─────────── */

inline void sw_fmt(std::string &out, const W &a, bool zagniezdzone, int glebia);

/* Rzecz abstrakcyjna: wszystko, co żyje pod wskaźnikiem. Każdy rodzaj nadpisuje jej uczynki. */
class Rzecz {
public:
    virtual ~Rzecz() = default;
    virtual Typ typ() const noexcept = 0;
    virtual std::string_view rodzaj() const noexcept = 0;
    virtual bool prawdziwa() const noexcept = 0;
    /* Długość, jeśli rzecz ją ma (ród jej nie ma). */
    virtual std::optional<std::size_t> dlugosc() const noexcept = 0;
    virtual void wypisz(std::string &out, bool zagniezdzone, int glebia) const = 0;
    virtual std::shared_ptr<Rzecz> kopia() const = 0;

protected:
    Rzecz() = default;
    Rzecz(const Rzecz &) = default;
    Rzecz &operator=(const Rzecz &) = default;
};

inline W::W(std::shared_ptr<Rzecz> r) noexcept : t_(r->typ()), i_(0), r_(std::move(r)) {}

/* Iterator po znakach pisma w UTF-8: znak to bajt z doczepionymi bajtami kontynuacji, więc i
 * zabłąkany bajt kontynuacji na samym początku (z pliku w złym kodowaniu) liczy się za znak. */
class ZnakIterator {
public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = std::string_view;
    using difference_type = std::ptrdiff_t;
    using pointer = void;
    using reference = std::string_view;

    ZnakIterator() = default;
    ZnakIterator(std::string_view s, std::size_t i) noexcept : s_(s), i_(i) {}

    std::string_view operator*() const noexcept { return s_.substr(i_, nastepny() - i_); }
    ZnakIterator &operator++() noexcept {
        i_ = nastepny();
        return *this;
    }
    ZnakIterator operator++(int) noexcept {
        ZnakIterator t = *this;
        ++*this;
        return t;
    }
    bool operator==(const ZnakIterator &o) const noexcept { return i_ == o.i_; }
    /* Bajt, od którego zaczyna się bieżący znak. */
    std::size_t bajt() const noexcept { return i_; }

private:
    std::size_t nastepny() const noexcept {
        std::size_t j = i_ + 1;
        while (j < s_.size() && (static_cast<unsigned char>(s_[j]) & 0xC0) == 0x80) ++j;
        return j;
    }
    std::string_view s_;
    std::size_t i_ = 0;
};
static_assert(std::forward_iterator<ZnakIterator>);

class Pismo final : public Rzecz {
public:
    explicit Pismo(std::string d) : d_(std::move(d)), zn_(static_cast<std::size_t>(std::distance(begin(), end()))) {}

    const std::string &tresc() const noexcept { return d_; }
    std::size_t znakow() const noexcept { return zn_; }
    ZnakIterator begin() const noexcept { return {d_, 0}; }
    ZnakIterator end() const noexcept { return {d_, d_.size()}; }
    /* Znak numer k (od zera); k mniejsze od liczby znaków. Pismo trzyma zakładkę w miejscu,
     * gdzie czytano ostatnio, więc «Dla każdego znaku» idzie po piśmie raz, a nie od początku
     * przy każdym znaku (n kroków zamiast n²/2). */
    std::string_view znak(std::size_t k) const {
        if (k < zakladka_.numer) zakladka_ = {};
        auto it = std::next(ZnakIterator(d_, zakladka_.bajt), static_cast<std::ptrdiff_t>(k - zakladka_.numer));
        zakladka_ = {k, it.bajt()};
        return *it;
    }

    Typ typ() const noexcept override { return Typ::Pismo; }
    std::string_view rodzaj() const noexcept override { return "piſmo"; }
    bool prawdziwa() const noexcept override { return !d_.empty(); }
    std::optional<std::size_t> dlugosc() const noexcept override { return zn_; }
    void wypisz(std::string &out, bool zagniezdzone, int) const override {
        if (zagniezdzone) out += "„";
        out += d_;
        if (zagniezdzone) out += "”";
    }
    std::shared_ptr<Rzecz> kopia() const override { return std::make_shared<Pismo>(*this); }

private:
    struct Zakladka {
        std::size_t numer = 0, bajt = 0;
    };
    const std::string d_;
    const std::size_t zn_;
    mutable Zakladka zakladka_;
};

class Regestr final : public Rzecz {
public:
    Regestr() = default;
    explicit Regestr(std::vector<W> el) : el_(std::move(el)) {}

    std::vector<W> &elementy() noexcept { return el_; }
    const std::vector<W> &elementy() const noexcept { return el_; }

    Typ typ() const noexcept override { return Typ::Regestr; }
    std::string_view rodzaj() const noexcept override { return "regeſtr"; }
    bool prawdziwa() const noexcept override { return !el_.empty(); }
    std::optional<std::size_t> dlugosc() const noexcept override { return el_.size(); }
    void wypisz(std::string &out, bool, int glebia) const override {
        out += "[";
        for (std::size_t i = 0; i < el_.size(); i++) {
            if (i) out += "; ";
            sw_fmt(out, el_[i], true, glebia + 1);
        }
        out += "]";
    }
    std::shared_ptr<Rzecz> kopia() const override { return std::make_shared<Regestr>(*this); }

private:
    std::vector<W> el_;
};

/* Spis: klucze i wartości w porządku wkładania, obok indeks skrótów (unordered_map) do szukania. */
class Spis final : public Rzecz {
public:
    /* Numer klucza; klucz już oczyszczony przez sw_klucz albo dowolna rzecz (wtedy pewnie brak). */
    std::optional<std::size_t> szukaj(W k) const {
        if (k.typ() == Typ::Ulamek && k.f() == std::floor(k.f()) && std::fabs(k.f()) < 9e18)
            k = W::liczba(static_cast<long long>(k.f()));
        if (k.typ() != Typ::Liczba && k.typ() != Typ::Pismo && k.typ() != Typ::Sad) return std::nullopt;
        auto it = indeks_.find(k);
        if (it == indeks_.end()) return std::nullopt;
        return it->second;
    }
    void wloz(const W &k, const W &v) {
        if (auto j = szukaj(k)) {
            wart_[*j] = v;
            return;
        }
        klucze_.push_back(k);
        wart_.push_back(v);
        indeks_.emplace(k, klucze_.size() - 1);
    }
    void wyrzuc(const W &k) {
        auto j = szukaj(k);
        if (!j) return;
        klucze_.erase(klucze_.begin() + static_cast<std::ptrdiff_t>(*j));
        wart_.erase(wart_.begin() + static_cast<std::ptrdiff_t>(*j));
        indeks_.clear();
        for (std::size_t i = 0; i < klucze_.size(); i++) indeks_.emplace(klucze_[i], i);
    }
    const std::vector<W> &klucze() const noexcept { return klucze_; }
    const std::vector<W> &wartosci() const noexcept { return wart_; }
    std::vector<W> &wartosci() noexcept { return wart_; }

    Typ typ() const noexcept override { return Typ::Spis; }
    std::string_view rodzaj() const noexcept override { return "ſpis"; }
    bool prawdziwa() const noexcept override { return !klucze_.empty(); }
    std::optional<std::size_t> dlugosc() const noexcept override { return klucze_.size(); }
    void wypisz(std::string &out, bool, int glebia) const override {
        out += "{";
        for (std::size_t i = 0; i < klucze_.size(); i++) {
            if (i) out += "; ";
            sw_fmt(out, klucze_[i], true, glebia + 1);
            out += ": ";
            sw_fmt(out, wart_[i], true, glebia + 1);
        }
        out += "}";
    }
    std::shared_ptr<Rzecz> kopia() const override { return std::make_shared<Spis>(*this); }

private:
    /* Skrót i równość kluczy (liczba, pismo, prawda albo fałsz) dla unordered_map. */
    struct Skrot {
        std::size_t operator()(const W &k) const noexcept {
            unsigned long long h;
            switch (k.typ()) {
            case Typ::Liczba:
                h = static_cast<unsigned long long>(k.i());
                h ^= h >> 33;
                h *= 0xff51afd7ed558ccdULL;
                return static_cast<std::size_t>(h ^ (h >> 33));
            case Typ::Sad: return k.b() ? 0x9e3779b97f4a7c15ULL : 0x7f4a7c159e3779b9ULL;
            case Typ::Pismo: return std::hash<std::string>{}(k.pismo().tresc());
            default: return 0;
            }
        }
    };
    struct Rowne {
        bool operator()(const W &a, const W &b) const noexcept;
    };

    std::vector<W> klucze_, wart_;
    std::unordered_map<W, std::size_t, Skrot, Rowne> indeks_;
};

/* Ród: abstrakcyjny przodek rodów Waszmości. Skryba wydaje dla każdego rodu klasę pochodną
 * z polami po imieniu, a ta nadpisuje miano, spis pól, dostęp do pola i kopię. Ród z rodu
 * (dziedziczenie) to klasa pochodna klasy przodka; uczynki rodu to jej metody wirtualne.
 * Rody żyją zawsze pod std::shared_ptr, więc metoda może podać dalej samą siebie (sam()). */
class Rod : public Rzecz, public std::enable_shared_from_this<Rod> {
public:
    /* Numery pól (w tablicy sw_pole_nazwy) w porządku, w jakim ród je wylicza. */
    virtual std::span<const int> pola() const noexcept = 0;
    /* Pole na miejscu z pola(); ród bez pól nie ma czego dać. */
    virtual W &pole(std::size_t) { throw std::out_of_range("ród bez pól"); }
    const W &pole(std::size_t miejsce) const { return const_cast<Rod *>(this)->pole(miejsce); }

    std::optional<std::size_t> miejsce(int pole) const noexcept {
        auto p = pola();
        auto it = std::ranges::find(p, pole);
        if (it == p.end()) return std::nullopt;
        return static_cast<std::size_t>(it - p.begin());
    }

    W sam();

    Typ typ() const noexcept final { return Typ::Rod; }
    bool prawdziwa() const noexcept final { return true; }
    std::optional<std::size_t> dlugosc() const noexcept final { return std::nullopt; }
    void wypisz(std::string &out, bool, int glebia) const final {
        out += rodzaj();
        auto p = pola();
        if (p.empty()) {
            out += " {}";
            return;
        }
        out += " { ";
        for (std::size_t k = 0; k < p.size(); k++) {
            if (k) out += "; ";
            out += sw_pole_nazwy[p[k]];
            out += ": ";
            sw_fmt(out, pole(k), true, glebia + 1);
        }
        out += " }";
    }
};

inline Pismo &W::pismo() const noexcept { return static_cast<Pismo &>(*r_); }
inline Regestr &W::regestr() const noexcept { return static_cast<Regestr &>(*r_); }
inline Spis &W::spis() const noexcept { return static_cast<Spis &>(*r_); }
inline Rod &W::rod() const noexcept { return static_cast<Rod &>(*r_); }

inline bool Spis::Rowne::operator()(const W &a, const W &b) const noexcept {
    if (a.typ() != b.typ()) return false;
    switch (a.typ()) {
    case Typ::Liczba: return a.i() == b.i();
    case Typ::Sad: return a.b() == b.b();
    case Typ::Pismo: return a.pismo().tresc() == b.pismo().tresc();
    default: return false;
    }
}

/* ─────────── bieg: jedyny w programie (singleton) ─────────── */

class Bieg {
public:
    static Bieg &instancja() {
        static Bieg bieg;
        return bieg;
    }
    Bieg(const Bieg &) = delete;
    Bieg &operator=(const Bieg &) = delete;

    void start(int argc, char **argv) {
        slowa.assign(argv + (argc > 0 ? 1 : 0), argv + argc);
        los.seed(static_cast<std::uint64_t>(std::time(nullptr)) ^ static_cast<std::uint64_t>(getpid()) ^
                 std::random_device{}());
    }

    /* Tryb wymazywania ekranu: 0 = wyjście do pliku albo rury (nie ma czego),
       1 = kody ANSI, 2 = stara konsola Windows (zmielić pustymi wierszami). */
    int ekran = 0;
    std::vector<std::string> slowa;
    std::mt19937_64 los;
    /* Rzeczy właśnie obwieszczane, od wierzchu w głąb: regestr, co mieści sam siebie, kończy się
     * „…” zamiast rozrastać się w 2^40 słów, gdy siebie samego ma dwakroć. */
    std::array<const void *, 48> droga{};
    /* Pary regestrów (albo spisów) właśnie porównywanych. Para, co wraca w głąb samej siebie,
     * uchodzi za równą — inaczej regestr zawierający sam siebie porównywałby się bez końca. */
    std::set<std::pair<const void *, const void *>> porownywane;

private:
    Bieg() = default;
};

/* ─────────── klątwy i grzechy (wyjątki) ─────────── */

inline W sw_pismo(std::string s) { return W(std::make_shared<Pismo>(std::move(s))); }
inline W sw_pismo_n(const char *s, std::size_t n) { return sw_pismo(std::string(s, n)); }
inline W sw_napis(const W &a);

/* Każda bieda biegu. `bieda()` to rzecz, którą dostaje «A w razie biedy, zwaney …». */
class Klatwa : public std::exception {
public:
    Klatwa(W bieda, int wiersz) : bieda_(std::move(bieda)), wiersz_(wiersz) {}
    const W &bieda() const noexcept { return bieda_; }
    int wiersz() const noexcept { return wiersz_; }
    /* Słowa obwieszczane, gdy nikt klątwy nie zdjął. */
    virtual std::string kazanie() const = 0;
    const char *what() const noexcept override { return "klątwa Sarmaty"; }

private:
    W bieda_;
    int wiersz_;
};

/* Grzech biegu: dzielenie przez zero, element poza regestrem, zły rodzaj rzeczy… */
class Grzech final : public Klatwa {
public:
    Grzech(int wiersz, std::string tresc) : Klatwa(sw_pismo(tresc), wiersz), tresc_(std::move(tresc)) {}
    std::string kazanie() const override { return tresc_; }

private:
    std::string tresc_;
};

/* «Rzuć klątwę X» — klątwą może być każda rzecz. */
class KlatwaRzucona final : public Klatwa {
public:
    using Klatwa::Klatwa;
    std::string kazanie() const override;
};

template <class... A> [[noreturn]] void sw_grzech(int wiersz, std::string_view wzor, const A &...a) {
    throw Grzech(wiersz, sklad(wzor, a...));
}

[[noreturn]] inline void sw_rzuc(const W &v, int L) { throw KlatwaRzucona(v, L); }

/* ─────────── wartości proste ─────────── */

inline W sw_liczba(long long i) noexcept { return W::liczba(i); }
inline W sw_ulamek(double f) noexcept { return W::ulamek(f); }
inline W sw_sad(bool b) noexcept { return W::sad(b); }

inline W sw_regestr_nowy() { return W(std::make_shared<Regestr>()); }
inline W sw_regestr_z(std::vector<W> el) { return W(std::make_shared<Regestr>(std::move(el))); }
inline W sw_regestr_z(std::initializer_list<W> el) { return sw_regestr_z(std::vector<W>(el)); }
inline void sw_wloz(const W &l, const W &v) { l.regestr().elementy().push_back(v); }

inline std::string_view sw_typ(const W &a) noexcept {
    switch (a.typ()) {
    case Typ::Nic: return "nicość";
    case Typ::Liczba: return "liczbá";
    case Typ::Ulamek: return "vłámek";
    case Typ::Sad: return "prawdá álbo fałſz";
    default: return a.rzecz()->rodzaj();
    }
}

/* ─────────── obwieszczanie ─────────── */

inline void sw_fmt_ulamek(std::string &out, double f) {
    if (std::isnan(f)) {
        out += "niewiadoma";
        return;
    }
    if (std::isinf(f)) {
        out += f > 0 ? "nieſkończoność" : "minus nieſkończoność";
        return;
    }
    std::array<char, 64> t{};
    std::snprintf(t.data(), t.size(), "%.10g", f);
    bool kropka = false;
    for (char *c = t.data(); *c; c++) {
        if (*c == '.') {
            *c = ',';
            kropka = true;
        }
        if (*c == 'e' || *c == 'n' || *c == 'i') kropka = true;
    }
    out += t.data();
    if (!kropka) out += ",0";
}

inline void sw_fmt(std::string &out, const W &a, bool zagniezdzone, int glebia) {
    if (glebia > 40) {
        out += "…";
        return;
    }
    if (const void *p = a.rzecz(); p && a.typ() != Typ::Pismo) {
        auto &droga = Bieg::instancja().droga;
        auto przodkowie = std::span(droga).first(static_cast<std::size_t>(glebia));
        if (std::ranges::find(przodkowie, p) != przodkowie.end()) {
            out += "…";
            return;
        }
        droga[static_cast<std::size_t>(glebia)] = p;
    }
    switch (a.typ()) {
    case Typ::Nic: out += "nic"; break;
    case Typ::Liczba: out += std::to_string(a.i()); break;
    case Typ::Ulamek: sw_fmt_ulamek(out, a.f()); break;
    case Typ::Sad: out += a.b() ? "prawda" : "fałsz"; break;
    default: a.rzecz()->wypisz(out, zagniezdzone, glebia); break;
    }
}

inline W sw_napis(const W &a) {
    if (a.typ() == Typ::Pismo) return a;
    std::string out;
    sw_fmt(out, a, false, 0);
    return sw_pismo(std::move(out));
}

inline std::string KlatwaRzucona::kazanie() const {
    /* Jak dawniej przez printf("%s"): pismo kończy się na pierwszym znaku zerowym. */
    return sklad("Klątwá nie zdięta: {}", sw_napis(bieda()).pismo().tresc().c_str());
}

inline W sw_zlacz(std::initializer_list<W> el) {
    std::string out;
    for (const W &w : el) sw_fmt(out, w, false, 0);
    return sw_pismo(std::move(out));
}

inline void sw_obwiesc(std::initializer_list<W> el, bool nowy_wiersz) {
    std::string out;
    bool pierwsza = true;
    for (const W &w : el) {
        if (!pierwsza) out += " ";
        pierwsza = false;
        sw_fmt(out, w, false, 0);
    }
    if (nowy_wiersz) out += "\n";
    if (!out.empty()) std::fwrite(out.data(), 1, out.size(), stdout);
}

/* „Wymaż ekran.” — gąbka po tablicy: kody ANSI, á gdzie się nie da, pustymi wierszami.
   Przy wyjściu do pliku albo rury gąbka suszy się w spokoju — nic nie robi. */
inline W sw_b_wymaz_ekran(int) {
    int ekran = Bieg::instancja().ekran;
    if (ekran == 1) {
        std::fputs("\033[2J\033[H", stdout); /* wymaż wszystko á wróć w lewy górny róg */
    } else if (ekran == 2) {
        for (int i = 0; i < 40; i++) std::fputc('\n', stdout);
    }
    std::fflush(stdout);
    return W{};
}

/* ─────────── prawdziwość i liczby całe ─────────── */

inline bool sw_prawdziwe(const W &a) noexcept {
    switch (a.typ()) {
    case Typ::Nic: return false;
    case Typ::Liczba: return a.i() != 0;
    case Typ::Ulamek: return a.f() != 0;
    case Typ::Sad: return a.b();
    default: return a.rzecz()->prawdziwa();
    }
}

inline long long sw_calk(const W &a, int L) {
    if (a.typ() == Typ::Liczba) return a.i();
    if (a.typ() == Typ::Ulamek && a.f() == std::floor(a.f()) && std::fabs(a.f()) < 9e18)
        return static_cast<long long>(a.f());
    sw_grzech(L, "Spodziewáno ſię liczby cáłey, á dano: {}.", sw_typ(a));
}

/* ─────────── rachunki ─────────── */

/* Liczba cała, co nie zmieści się w 64 bitach, przechodzi w ułamek (jak przy dzieleniu
 * LLONG_MIN przez -1), miast się przekręcić — w C++ takie przekręcenie to rzecz niedozwolona. */
inline W sw_dodac(const W &a, const W &b, int L) {
    long long r;
    if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba && !__builtin_add_overflow(a.i(), b.i(), &r))
        return sw_liczba(r);
    if (a.liczbowa() && b.liczbowa()) return sw_ulamek(a.d() + b.d());
    if (a.typ() == Typ::Pismo || b.typ() == Typ::Pismo) return sw_zlacz({a, b});
    if (a.typ() == Typ::Regestr && b.typ() == Typ::Regestr) {
        std::vector<W> el = a.regestr().elementy();
        const auto &drugie = b.regestr().elementy();
        el.insert(el.end(), drugie.begin(), drugie.end());
        return sw_regestr_z(std::move(el));
    }
    sw_grzech(L, "Nie godzi ſię dodáwáć rzeczy tákich: {} i {}.", sw_typ(a), sw_typ(b));
}

inline W sw_odjac(const W &a, const W &b, int L) {
    long long r;
    if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba && !__builtin_sub_overflow(a.i(), b.i(), &r))
        return sw_liczba(r);
    if (a.liczbowa() && b.liczbowa()) return sw_ulamek(a.d() - b.d());
    sw_grzech(L, "Odeymowáć możná ieno liczby, á tu ſą: {} i {}.", sw_typ(a), sw_typ(b));
}

inline W sw_powiel(const W &s, long long n, int L) {
    if (n < 0) sw_grzech(L, "Piſmá vieymną liczbę rázy powielić nie ſpoſób.");
    const std::string &d = s.pismo().tresc();
    if (d.empty()) return s; /* „” razy 10^18 kręciłoby się wieki, by dać „” */
    std::string out;
    for (long long i = 0; i < n; i++) out += d;
    return sw_pismo(std::move(out));
}

inline W sw_razy(const W &a, const W &b, int L) {
    long long r;
    if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba && !__builtin_mul_overflow(a.i(), b.i(), &r))
        return sw_liczba(r);
    if (a.liczbowa() && b.liczbowa()) return sw_ulamek(a.d() * b.d());
    if (a.typ() == Typ::Pismo && b.liczbowa()) return sw_powiel(a, sw_calk(b, L), L);
    if (a.liczbowa() && b.typ() == Typ::Pismo) return sw_powiel(b, sw_calk(a, L), L);
    sw_grzech(L, "Mnożyć możná ieno liczby, á tu ſą: {} i {}.", sw_typ(a), sw_typ(b));
}

inline W sw_przez(const W &a, const W &b, int L) {
    if (!a.liczbowa() || !b.liczbowa())
        sw_grzech(L, "Dźielić możná ieno liczby, á tu ſą: {} i {}.", sw_typ(a), sw_typ(b));
    if (b.d() == 0) sw_grzech(L, "Dźielić przez zero ſię ważyſz? Rzecz bezbożna.");
    if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba) {
        /* LLONG_MIN / -1 nie mieści się w liczbie (a w C++ pada od SIGFPE). */
        if (b.i() == -1) return a.i() == LLONG_MIN ? sw_ulamek(-static_cast<double>(a.i())) : sw_liczba(-a.i());
        if (a.i() % b.i() == 0) return sw_liczba(a.i() / b.i());
    }
    return sw_ulamek(a.d() / b.d());
}

inline W sw_modulo(const W &a, const W &b, int L) {
    if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba) {
        if (b.i() == 0) sw_grzech(L, "Reſzty z dźielenia przez zero nie dobędźieſz.");
        if (b.i() == -1) return sw_liczba(0); /* LLONG_MIN % -1 pada w C++ od SIGFPE */
        long long r = a.i() % b.i();
        if (r != 0 && ((r < 0) != (b.i() < 0))) r += b.i();
        return sw_liczba(r);
    }
    if (a.liczbowa() && b.liczbowa()) {
        if (b.d() == 0) sw_grzech(L, "Reſzty z dźielenia przez zero nie dobędźieſz.");
        /* Jak u liczb całych: reszta ma znak dzielnika. */
        double r = std::fmod(a.d(), b.d());
        if (r != 0 && ((r < 0) != (b.d() < 0))) r += b.d();
        return sw_ulamek(r);
    }
    sw_grzech(L, "Reſztę z dźielenia brác możná ieno z liczb, á tu ſą: {} i {}.", sw_typ(a), sw_typ(b));
}

inline W sw_potega(const W &a, const W &b, int L) {
    if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba && b.i() >= 0) {
        long long r = 1, x = a.i(), e = b.i();
        bool za_wielka = false;
        while (e > 0 && !za_wielka) {
            if (e & 1) za_wielka |= __builtin_mul_overflow(r, x, &r);
            e >>= 1;
            if (e) za_wielka |= __builtin_mul_overflow(x, x, &x);
        }
        if (!za_wielka) return sw_liczba(r);
    }
    if (a.liczbowa() && b.liczbowa()) return sw_ulamek(std::pow(a.d(), b.d()));
    sw_grzech(L, "Do potęgi podnośić możná ieno liczby, á tu ſą: {} i {}.", sw_typ(a), sw_typ(b));
}

inline W sw_przeciwne(const W &a, int L) {
    if (a.typ() == Typ::Liczba) return a.i() == LLONG_MIN ? sw_ulamek(-static_cast<double>(a.i())) : sw_liczba(-a.i());
    if (a.typ() == Typ::Ulamek) return sw_ulamek(-a.f());
    sw_grzech(L, "Przećiwieńſtwá ma ieno liczbá, nie {}.", sw_typ(a));
}

/* ─────────── porównania ─────────── */

inline bool sw_rowne_(const W &a, const W &b);

/* Porównanie dwóch rzeczy złożonych; para już porównywana w głębi uchodzi za równą. */
template <class Porownanie> bool sw_rowne_w_glab(const void *x, const void *y, Porownanie &&porownaj) {
    auto &w_toku = Bieg::instancja().porownywane;
    auto [miejsce, nowa] = w_toku.insert({x, y});
    if (!nowa) return true;
    bool r = porownaj();
    w_toku.erase(miejsce);
    return r;
}

/* Liczba cała przeciw ułamkowi: -1, 0, 1, a 2 dla niewiadomej. Nie przez (double)i, bo powyżej
 * 2^53 rzutowanie gubi cyfry i 9007199254740993 wyszłoby równe 9007199254740992,0. */
inline int sw_cmp_i_f(long long i, double f) {
    if (std::isnan(f)) return 2;
    if (f >= 9223372036854775808.0) return -1;
    if (f < -9223372036854775808.0) return 1;
    double fl = std::floor(f);
    long long k = static_cast<long long>(fl);
    if (i != k) return i < k ? -1 : 1;
    return f > fl ? -1 : 0;
}

inline bool sw_rowne_(const W &a, const W &b) {
    if (a.liczbowa() && b.liczbowa()) {
        if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba) return a.i() == b.i();
        if (a.typ() == Typ::Liczba) return sw_cmp_i_f(a.i(), b.f()) == 0;
        if (b.typ() == Typ::Liczba) return sw_cmp_i_f(b.i(), a.f()) == 0;
        return a.d() == b.d();
    }
    if (a.typ() != b.typ()) return false;
    switch (a.typ()) {
    case Typ::Nic: return true;
    case Typ::Sad: return a.b() == b.b();
    case Typ::Pismo: return a.pismo().tresc() == b.pismo().tresc();
    case Typ::Regestr: {
        const auto &x = a.regestr().elementy(), &y = b.regestr().elementy();
        if (&x == &y) return true;
        if (x.size() != y.size()) return false;
        return sw_rowne_w_glab(&x, &y, [&] { return std::ranges::equal(x, y, sw_rowne_); });
    }
    case Typ::Rod: return a.rzecz() == b.rzecz();
    case Typ::Spis: {
        const Spis &x = a.spis(), &y = b.spis();
        if (&x == &y) return true;
        if (x.klucze().size() != y.klucze().size()) return false;
        return sw_rowne_w_glab(&x, &y, [&] {
            for (std::size_t i = 0; i < x.klucze().size(); i++) {
                auto j = y.szukaj(x.klucze()[i]);
                if (!j || !sw_rowne_(x.wartosci()[i], y.wartosci()[*j])) return false;
            }
            return true;
        });
    }
    default: return false;
    }
}

inline int sw_porownaj(const W &a, const W &b, int L) {
    if (a.liczbowa() && b.liczbowa()) {
        if (a.typ() == Typ::Liczba && b.typ() == Typ::Liczba) return (a.i() > b.i()) - (a.i() < b.i());
        if (a.typ() == Typ::Liczba) {
            int c = sw_cmp_i_f(a.i(), b.f());
            return c == 2 ? 0 : c;
        }
        if (b.typ() == Typ::Liczba) {
            int c = sw_cmp_i_f(b.i(), a.f());
            return c == 2 ? 0 : -c;
        }
        double x = a.d(), y = b.d();
        return (x > y) - (x < y);
    }
    if (a.typ() == Typ::Pismo && b.typ() == Typ::Pismo) {
        int c = a.pismo().tresc().compare(b.pismo().tresc());
        return (c > 0) - (c < 0);
    }
    sw_grzech(L, "Nie dá ſię porównáć rzeczy tákich: {} i {}.", sw_typ(a), sw_typ(b));
}

inline W sw_rowne(const W &a, const W &b, int) { return sw_sad(sw_rowne_(a, b)); }
inline W sw_rozne(const W &a, const W &b, int) { return sw_sad(!sw_rowne_(a, b)); }
inline W sw_mniejsze(const W &a, const W &b, int L) { return sw_sad(sw_porownaj(a, b, L) < 0); }
inline W sw_wieksze(const W &a, const W &b, int L) { return sw_sad(sw_porownaj(a, b, L) > 0); }
inline W sw_niewieksze(const W &a, const W &b, int L) { return sw_sad(sw_porownaj(a, b, L) <= 0); }
inline W sw_niemniejsze(const W &a, const W &b, int L) { return sw_sad(sw_porownaj(a, b, L) >= 0); }

inline W sw_podzielne(const W &a, const W &b, int L) {
    long long x = sw_calk(a, L), y = sw_calk(b, L);
    if (y == 0) sw_grzech(L, "Przez zero nic ſię nie dźieli — rzecz bezbożna.");
    return sw_sad(y == -1 || x % y == 0);
}

inline W sw_parzyste(const W &a, int L) { return sw_sad(sw_calk(a, L) % 2 == 0); }
inline W sw_nieparzyste(const W &a, int L) { return sw_sad(sw_calk(a, L) % 2 != 0); }

inline W sw_dodatnie(const W &a, int L) {
    if (!a.liczbowa()) sw_grzech(L, "Dodátnia bywa ieno liczbá, nie {}.", sw_typ(a));
    return sw_sad(a.d() > 0);
}

inline W sw_ujemne(const W &a, int L) {
    if (!a.liczbowa()) sw_grzech(L, "Vieymna bywa ieno liczbá, nie {}.", sw_typ(a));
    return sw_sad(a.d() < 0);
}

inline W sw_puste(const W &a, int L) {
    switch (a.typ()) {
    case Typ::Nic: return sw_sad(true);
    case Typ::Pismo:
    case Typ::Regestr:
    case Typ::Spis: return sw_sad(a.rzecz()->dlugosc() == 0u);
    default: sw_grzech(L, "Puſtá bywa ieno rzecz, co coś mieśći, nie {}.", sw_typ(a));
    }
}

/* ─────────── elementy ─────────── */

inline W sw_znak(const Pismo &p, std::size_t k) { return sw_pismo(std::string(p.znak(k))); }

inline std::size_t sw_indeks(const W &i, std::size_t dl, int L) {
    long long k = sw_calk(i, L);
    if (k == 0) sw_grzech(L, "Elementu zerowego nie mász — liczymy od iednego, iáko Pan Bóg przykazał.");
    if (k < 1 || k > static_cast<long long>(dl)) {
        if (dl == 0) sw_grzech(L, "Śięgaſz po element {}, á tu pusto — ani iednego nie mász.", k);
        sw_grzech(L, "Śięgaſz po element {}, á ieſt ich ledwie {}.", k, static_cast<long long>(dl));
    }
    return static_cast<std::size_t>(k - 1);
}

/* ─────────── spisy ─────────── */

/* Klucz zdatny do spisu; ułamek bez reszty staje się liczbą, by 2 i 2,0 trafiały w jedno. */
inline W sw_klucz(const W &k, int L) {
    if (k.typ() == Typ::Ulamek && k.f() == std::floor(k.f()) && std::fabs(k.f()) < 9e18)
        return sw_liczba(static_cast<long long>(k.f()));
    if (k.typ() == Typ::Liczba || k.typ() == Typ::Pismo || k.typ() == Typ::Sad) return k;
    sw_grzech(L, "Kluczem w ſpiśie bywá liczbá, piſmo álbo prawdá, nie {}.", sw_typ(k));
}

inline W sw_spis_nowy() { return W(std::make_shared<Spis>()); }

inline void sw_spis_wloz(const W &sp, const W &k, const W &v, int L) { sp.spis().wloz(sw_klucz(k, L), v); }

/* Spis z par {klucz, wartość}. */
inline W sw_spis_z(std::initializer_list<std::pair<W, W>> pary, int L) {
    W w = sw_spis_nowy();
    for (const auto &[k, v] : pary) sw_spis_wloz(w, k, v, L);
    return w;
}

inline W sw_spis_wez(const W &sp, const W &k, int L) {
    auto j = sp.spis().szukaj(sw_klucz(k, L));
    return j ? sp.spis().wartosci()[*j] : W{};
}

inline W sw_b_klucze(const W &x, int L) {
    if (x.typ() != Typ::Spis) sw_grzech(L, "Klucze ma ieno ſpis, nie {}.", sw_typ(x));
    return sw_regestr_z(x.spis().klucze());
}

inline W sw_b_wartosci(const W &x, int L) {
    if (x.typ() != Typ::Spis) sw_grzech(L, "Wártośći po kluczach ma ieno ſpis, nie {}.", sw_typ(x));
    return sw_regestr_z(x.spis().wartosci());
}

/* Zaczątek dla «Zwiększ ceny pod „chleb”», gdy klucza jeszcze nie ma: zero, jedynka,
 * puste pismo albo nowy regestr — zależnie od tego, co się dokłada.
 * Rachunki: 0 dodać, 1 odjąć, 2 mnożyć, 3 dzielić, 4 dołożyć. */
inline W sw_zaczatek(const W &cur, const W &v, int rachunek) {
    if (cur.typ() != Typ::Nic) return cur;
    /* «Dodaj» zaczyna od regestru i dla liczb (statut: „brakujący klucz zaczyna od pustego
     * regestru”), inaczej «Dodaj 5 do ocen pod „Jan”» liczyłoby 0 + 5, a nie [5]. */
    if (rachunek == 4) return sw_regestr_nowy();
    if (v.liczbowa()) return rachunek == 2 ? sw_liczba(1) : rachunek == 3 ? cur : sw_liczba(0);
    if (rachunek == 0 && v.typ() == Typ::Pismo) return sw_pismo("");
    return cur;
}

/* ─────────── regestry ─────────── */

inline W sw_element(const W &c, const W &i, int L) {
    if (c.typ() == Typ::Spis) return sw_spis_wez(c, i, L);
    if (c.typ() == Typ::Regestr) {
        auto &el = c.regestr().elementy();
        return el[sw_indeks(i, el.size(), L)];
    }
    if (c.typ() == Typ::Pismo) return sw_znak(c.pismo(), sw_indeks(i, c.pismo().znakow(), L));
    sw_grzech(L, "Z rzeczy tákiey ({}) elementu nie wyiąć.", sw_typ(c));
}

inline void sw_ustaw(const W &c, const W &i, const W &v, int L) {
    if (c.typ() == Typ::Pismo) sw_grzech(L, "Piſmá zmieniáć nie lza — vtwórz nowe.");
    if (c.typ() == Typ::Spis) {
        sw_spis_wloz(c, i, v, L);
        return;
    }
    if (c.typ() != Typ::Regestr) sw_grzech(L, "Z rzeczy tákiey ({}) elementu nie zmienić.", sw_typ(c));
    auto &el = c.regestr().elementy();
    el[sw_indeks(i, el.size(), L)] = v;
}

inline W sw_ostatni(const W &c, int L) {
    if (c.typ() == Typ::Regestr) {
        auto &el = c.regestr().elementy();
        if (el.empty()) sw_grzech(L, "Regeſtr puſty — oſtátniego elementu w nim nie ma.");
        return el.back();
    }
    if (c.typ() == Typ::Pismo) {
        if (!c.pismo().znakow()) sw_grzech(L, "Piſmo puſte — oſtátniey litery w nim nie ma.");
        return sw_znak(c.pismo(), c.pismo().znakow() - 1);
    }
    sw_grzech(L, "Z rzeczy tákiey ({}) elementu nie wyiąć.", sw_typ(c));
}

inline void sw_ustaw_ostatni(const W &c, const W &v, int L) {
    if (c.typ() != Typ::Regestr) sw_grzech(L, "Zmieniáć możná ieno elementy regeſtru.");
    auto &el = c.regestr().elementy();
    if (el.empty()) sw_grzech(L, "Regeſtr puſty — oſtátniego elementu w nim nie ma.");
    el.back() = v;
}

inline W sw_dlugosc(const W &c, int L) {
    if (Rzecz *r = c.rzecz())
        if (auto n = r->dlugosc()) return sw_liczba(static_cast<long long>(*n));
    sw_grzech(L, "Długośći nie ma rzecz táka: {}.", sw_typ(c));
}

/* «Dla każdego x z c»: długość czyta się co obrót, by pętla widziała, co w niej dołożono. */
inline long long sw_iter_dl(const W &c, int L) {
    if (Rzecz *r = c.rzecz())
        if (auto n = r->dlugosc()) return static_cast<long long>(*n);
    sw_grzech(L, "Po rzeczy tákiey ({}) chodźić element po elemenćie nie ſpoſób.", sw_typ(c));
}

inline W sw_iter_el(const W &c, long long k, int) {
    auto i = static_cast<std::size_t>(k);
    if (c.typ() == Typ::Regestr) return c.regestr().elementy()[i];
    if (c.typ() == Typ::Spis) return c.spis().klucze()[i];
    return sw_znak(c.pismo(), i);
}

inline W sw_wspak(const W &a, int L) {
    if (a.typ() == Typ::Regestr) {
        const auto &el = a.regestr().elementy();
        return sw_regestr_z(std::vector<W>(el.rbegin(), el.rend()));
    }
    if (a.typ() == Typ::Pismo) {
        const Pismo &p = a.pismo();
        std::vector<std::string_view> znaki(p.begin(), p.end());
        std::string out;
        out.reserve(p.tresc().size());
        for (auto z = znaki.rbegin(); z != znaki.rend(); ++z) out += *z;
        return sw_pismo(std::move(out));
    }
    sw_grzech(L, "Wſpak czytáć możná piſmo álbo regeſtr, nie {}.", sw_typ(a));
}

inline W sw_zawiera(const W &c, const W &x, int L) {
    if (c.typ() == Typ::Regestr)
        return sw_sad(std::ranges::any_of(c.regestr().elementy(), [&](const W &e) { return sw_rowne_(e, x); }));
    if (c.typ() == Typ::Pismo) {
        if (x.typ() == Typ::Nic) return sw_sad(false); /* inaczej „nicpoń” zawierałby nic */
        return sw_sad(c.pismo().tresc().find(sw_napis(x).pismo().tresc()) != std::string::npos);
    }
    if (c.typ() == Typ::Spis) return sw_sad(c.spis().szukaj(x).has_value());
    sw_grzech(L, "Rzecz táka ({}) niczego w ſobie nie mieśći.", sw_typ(c));
}

inline W sw_dodaj(const W &cel, const W &v, int L) {
    if (cel.typ() == Typ::Regestr) {
        sw_wloz(cel, v);
        return cel;
    }
    return sw_dodac(cel, v, L);
}

inline void sw_usun(const W &c, const W &i, int L) {
    if (c.typ() != Typ::Regestr) sw_grzech(L, "Uſuwáć możná ieno z regeſtru, nie z: {}.", sw_typ(c));
    auto &el = c.regestr().elementy();
    if (i.typ() == Typ::Nic) {
        if (el.empty()) sw_grzech(L, "Regeſtr puſty — nie máſz czego uſuwáć.");
        el.pop_back();
        return;
    }
    el.erase(el.begin() + static_cast<std::ptrdiff_t>(sw_indeks(i, el.size(), L)));
}

/* «Usuń „chleb” z cen»: ze spisu wyrzuca klucz, z regestru pierwszy równy element. */
inline W sw_usun_wartosc(const W &c, const W &v, int L) {
    if (c.typ() == Typ::Spis) {
        c.spis().wyrzuc(v);
        return W{};
    }
    if (c.typ() != Typ::Regestr)
        sw_grzech(L, "Uſuwáć możná ieno z regeſtru álbo ze ſpiſu, nie z: {}.", sw_typ(c));
    auto &el = c.regestr().elementy();
    auto it = std::ranges::find_if(el, [&](const W &e) { return sw_rowne_(e, v); });
    if (it != el.end()) el.erase(it);
    return W{};
}

/* ─────────── rody ─────────── */

/* «nowy Punkt o szerokości 3 i wysokości 4»: R to klasa rodu wydana przez skrybę. */
template <std::derived_from<Rod> R> W sw_nowy(std::initializer_list<std::pair<int, W>> wartosci, int L) {
    auto o = std::make_shared<R>();
    for (const auto &[pole, w] : wartosci) {
        auto m = o->miejsce(pole);
        if (!m) sw_grzech(L, "Ród {} nie ma polá „{}”.", o->rodzaj(), sw_pole_nazwy[pole]);
        o->pole(*m) = w;
    }
    return W(std::move(o));
}

/* «x iest Punktem»: rozpoznanie klasy rodu w biegu (dynamic_cast). */
template <std::derived_from<Rod> R> W sw_jest_rodu(const W &a) {
    return sw_sad(a.typ() == Typ::Rod && dynamic_cast<const R *>(a.rzecz()) != nullptr);
}

inline W &sw_pole_ref(const W &o, int pole, int L) {
    if (o.typ() != Typ::Rod) sw_grzech(L, "Pole „{}” máią ieno rody, á tu ieſt: {}.", sw_pole_nazwy[pole], sw_typ(o));
    auto m = o.rod().miejsce(pole);
    if (!m) sw_grzech(L, "Ród {} nie ma polá „{}”.", o.rod().rodzaj(), sw_pole_nazwy[pole]);
    return o.rod().pole(*m);
}

inline W sw_pole(const W &o, int pole, int L) { return sw_pole_ref(o, pole, L); }

/* Ród, którego uczynek trwa, jako wartość programu (w uczynku rodu zwie się «ten»). */
inline W Rod::sam() { return W(shared_from_this()); }

/* «kodowanie z kodownika i tekstu»: rzecz zerowa musi być rodu R (albo jego potomkiem);
 * metodę wybiera potem jej klasa (wirtualnie). Wskaźnik dzielony trzyma ród przy życiu,
 * póki metoda trwa. */
template <std::derived_from<Rod> R>
std::shared_ptr<R> sw_ku(const W &a, std::string_view uczynek, std::string_view rod, int L) {
    std::shared_ptr<R> r;
    if (a.typ() == Typ::Rod) r = std::dynamic_pointer_cast<R>(a.wskaznik());
    if (!r) {
        std::string_view dano = a.typ() == Typ::Rod ? a.rod().rodzaj() : sw_typ(a);
        sw_grzech(L, "Vczynek „{}” przyſtoi rodowi {} (y iego potomkom), á dano mu: {}.", uczynek, rod, dano);
    }
    return r;
}
inline void sw_ustaw_pole(const W &o, int pole, const W &v, int L) { sw_pole_ref(o, pole, L) = v; }

/* ─────────── sortowanie (stateczne, przez scalanie) ─────────── */

/* Scalanie na miejscu: porządek porównań (a zatem i grzech, gdy rzeczy porównać się nie da)
 * zawsze ten sam, a rzecz, która rzuci w połowie, zostawia regestr cały, tylko nie dosortowany. */
template <std::random_access_iterator It, class Mniejsze>
void sw_scal(It a, std::size_t n, std::vector<W> &tmp, const Mniejsze &mniejsze) {
    if (n < 2) return;
    std::size_t m = n / 2;
    sw_scal(a, m, tmp, mniejsze);
    sw_scal(a + static_cast<std::ptrdiff_t>(m), n - m, tmp, mniejsze);
    std::size_t i = 0, j = m, k = 0;
    while (i < m && j < n) tmp[k++] = mniejsze(a[j], a[i]) ? a[j++] : a[i++];
    while (i < m) tmp[k++] = a[i++];
    while (j < n) tmp[k++] = a[j++];
    std::copy_n(tmp.begin(), n, a);
}

inline void sw_sortuj(const W &c, int pole, bool malejaco, int L) {
    if (c.typ() != Typ::Regestr) sw_grzech(L, "Sortowáć możná ieno regeſtr, nie: {}.", sw_typ(c));
    std::function<bool(const W &, const W &)> mniejsze = [=](const W &x, const W &y) {
        int r;
        if (pole >= 0) {
            W a = sw_pole(x, pole, L);
            r = sw_porownaj(a, sw_pole(y, pole, L), L);
        } else {
            r = sw_porownaj(x, y, L);
        }
        return (malejaco ? -r : r) < 0;
    };
    auto &el = c.regestr().elementy();
    std::vector<W> tmp(el.size());
    sw_scal(el.begin(), el.size(), tmp, mniejsze);
}

/* ─────────── wejście ─────────── */

/* Słowo z wejścia: liczba, jeśli wygląda na liczbę, inaczej pismo. */
inline W sw_auto(std::string_view s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
    if (a < b && b - a < 60) {
        std::string t(s.substr(a, b - a));
        t.resize(std::strlen(t.c_str())); /* jak w C: słowo kończy się na pierwszym znaku zerowym */
        bool cyfra = false, obce = false;
        for (char &c : t) {
            if (c == ',') c = '.';
            if (c >= '0' && c <= '9') cyfra = true;
            /* strtod czyta i liczby szesnastkowe („0x10”); te są pismem, nie liczbą. */
            if (c == 'x' || c == 'X') obce = true;
        }
        if (cyfra && !obce) {
            char *end;
            errno = 0;
            long long i = std::strtoll(t.c_str(), &end, 10);
            /* Liczba ponad miarę („99999999999999999999”) nie przycina się po cichu do LLONG_MAX. */
            if (*end == 0 && errno != ERANGE) return sw_liczba(i);
            double f = std::strtod(t.c_str(), &end);
            if (*end == 0) return sw_ulamek(f);
        }
    }
    return sw_pismo(std::string(s));
}

/* Wiersz z wejścia razem z końcem «\n»; nic, gdy wejście już wyschło. */
inline std::optional<std::string> sw_wiersz_wejscia() {
    std::string l;
    int c;
    while ((c = std::getchar()) != EOF) {
        l += static_cast<char>(c);
        if (c == '\n') break;
    }
    if (l.empty()) return std::nullopt;
    return l;
}

inline W sw_zapytaj(const W &pytanie) {
    if (pytanie.typ() != Typ::Nic) {
        W napis = sw_napis(pytanie); /* trzyma pismo przy życiu, póki je piszemy */
        const std::string &p = napis.pismo().tresc();
        std::fwrite(p.data(), 1, p.size(), stdout);
    }
    std::fflush(stdout);
    auto l = sw_wiersz_wejscia();
    if (!l) return W{};
    while (!l->empty() && (l->back() == '\n' || l->back() == '\r')) l->pop_back();
    return sw_auto(*l);
}

inline W sw_wczytaj() {
    std::fflush(stdout);
    auto bialy = [](int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    int c;
    do c = std::getchar();
    while (bialy(c));
    if (c == EOF) return W{};
    std::string slowo;
    while (c != EOF && !bialy(c)) {
        slowo += static_cast<char>(c);
        c = std::getchar();
    }
    return sw_auto(slowo);
}

/* ─────────── pliki ─────────── */

/* Strażnik pliku (RAII): zamyka go sam, choćby po drodze padł grzech. */
struct ZamknijPlik {
    void operator()(std::FILE *f) const noexcept { std::fclose(f); }
};
using Plik = std::unique_ptr<std::FILE, ZamknijPlik>;

/* Strażnik katalogu (RAII), nie do skopiowania: jeden katalog, jedno zamknięcie. */
class Katalog {
public:
    explicit Katalog(const std::string &sciezka) : d_(opendir(sciezka.c_str())) {}
    ~Katalog() {
        if (d_) closedir(d_);
    }
    Katalog(const Katalog &) = delete;
    Katalog &operator=(const Katalog &) = delete;
    explicit operator bool() const noexcept { return d_ != nullptr; }

    /* Miana wszystkiego w katalogu, bez «.» i «..», po porządku bajtów. */
    std::vector<std::string> miana() {
        std::vector<std::string> m;
        while (dirent *e = readdir(d_)) {
            std::string_view n = e->d_name;
            if (n != "." && n != "..") m.emplace_back(n);
        }
        std::ranges::sort(m);
        return m;
    }

private:
    DIR *d_;
};

/* Pismo w roli ścieżki. Znak zerowy w środku uciąłby ją po cichu (C czyta do zera)
 * i program sięgnąłby po cudzy plik — „tajne\0.txt” znaczyłoby „tajne”. */
inline bool sw_ma_zero(const W &path) { return path.pismo().tresc().find('\0') != std::string::npos; }
inline std::string sw_sciezka(const W &p, int L) {
    W path = sw_napis(p);
    if (sw_ma_zero(path)) sw_grzech(L, "Śćieżká nie może záwieráć znáku zerowego.");
    return path.pismo().tresc();
}

inline bool sw_jest_katalogiem(const std::string &sciezka) {
    struct stat st;
    return stat(sciezka.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

inline W sw_b_tresc(const W &p, int L) {
    std::string path = sw_sciezka(p, L);
    Plik f(std::fopen(path.c_str(), "rb"));
    if (!f) {
        /* Ná Windows otworzyć kátálogu iáko pliku nie vdáło ſię wcale,
         * á przecie y tu kázánie o kátálogu prziſtoi, nie o bráku pliku. */
        if (sw_jest_katalogiem(path)) sw_grzech(L, "„{}” ieſt kátálogiem, nie plikiem.", path);
        sw_grzech(L, "Pliku „{}” nie názleźiono.", path);
    }
    /* Ná Linuxie kátálog otworzyć ſię dá, choć czytáć z niego nie ſpoſób. */
    if (struct stat st; fstat(fileno(f.get()), &st) == 0 && S_ISDIR(st.st_mode))
        sw_grzech(L, "„{}” ieſt kátálogiem, nie plikiem.", path);
    std::string tresc;
    std::array<char, 4096> t;
    std::size_t n;
    while ((n = std::fread(t.data(), 1, t.size(), f.get())) > 0) tresc.append(t.data(), n);
    if (std::ferror(f.get())) {
        int blad = errno;
        f.reset();
        sw_grzech(L, "Pliku „{}” odczytáć nie ſpoſób: {}.", path, std::strerror(blad));
    }
    return sw_pismo(std::move(tresc));
}

inline W sw_b_wiersze(const W &p, int L) {
    W t = sw_b_tresc(p, L);
    W w = sw_regestr_nowy();
    std::string_view s = t.pismo().tresc();
    std::size_t n = s.size(), a = 0;
    for (std::size_t i = 0; i <= n; i++) {
        if (i == n || s[i] == '\n') {
            if (i == n && a == n) break;
            std::size_t e = i;
            if (e > a && s[e - 1] == '\r') e--;
            sw_wloz(w, sw_pismo(std::string(s.substr(a, e - a))));
            a = i + 1;
        }
    }
    return w;
}

inline void sw_zapisz(const W &tresc, const W &p, bool dopisz, int L) {
    std::string path = sw_sciezka(p, L);
    Plik f(std::fopen(path.c_str(), dopisz ? "ab" : "wb"));
    if (!f) sw_grzech(L, "Do pliku „{}” piſáć nie podobná.", path);
    std::string out;
    if (tresc.typ() == Typ::Regestr) {
        for (const W &w : tresc.regestr().elementy()) {
            sw_fmt(out, w, false, 0);
            out += "\n";
        }
    } else {
        sw_fmt(out, tresc, false, 0);
        out += "\n";
    }
    std::fwrite(out.data(), 1, out.size(), f.get());
}

/* «Zapisz bajty kodu do pliku „kod.bin”»: regestr liczb od 0 do 255 idzie do pliku surowo. */
inline std::string sw_na_bajty(const W &r, int L) {
    if (r.typ() != Typ::Regestr) sw_grzech(L, "Bájty to regeſtr liczb od 0 do 255, á tu ieſt: {}.", sw_typ(r));
    std::string out;
    out.reserve(r.regestr().elementy().size());
    std::size_t k = 0;
    for (const W &b : r.regestr().elementy()) {
        k++;
        if (b.typ() != Typ::Liczba || b.i() < 0 || b.i() > 255)
            sw_grzech(L, "Bájt nr {} nie ieſt liczbą od 0 do 255.", k);
        out.push_back(static_cast<char>(static_cast<unsigned char>(b.i())));
    }
    return out;
}

inline void sw_zapisz_bajty(const W &bajty, const W &p, bool dopisz, int L) {
    std::string out = sw_na_bajty(bajty, L);
    std::string path = sw_sciezka(p, L);
    Plik f(std::fopen(path.c_str(), dopisz ? "ab" : "wb"));
    if (!f) sw_grzech(L, "Do pliku „{}” piſáć nie podobná.", path);
    if (std::fwrite(out.data(), 1, out.size(), f.get()) != out.size())
        sw_grzech(L, "Do pliku „{}” nie zapiſáło ſię wſzyſtko.", path);
}

inline W sw_z_bajtow(std::string_view d) {
    W w = sw_regestr_nowy();
    w.regestr().elementy().reserve(d.size());
    for (unsigned char c : d) sw_wloz(w, sw_liczba(c));
    return w;
}

/* «bajty pliku „kod.bin”»: regestr liczb od 0 do 255. */
inline W sw_b_bajty_pliku(const W &p, int L) { return sw_z_bajtow(sw_b_tresc(p, L).pismo().tresc()); }

/* «bajty pisma „ż”»: pismo w UTF-8, bajt po bajcie ([197; 188]). */
inline W sw_b_bajty_pisma(const W &p, int L) {
    if (p.typ() != Typ::Pismo) sw_grzech(L, "Bájty piſmá dobywá ſię z piſmá, nie z: {}.", sw_typ(p));
    return sw_z_bajtow(p.pismo().tresc());
}

/* «pismo z bajtów [197; 188]»: z powrotem „ż”. */
inline W sw_b_pismo_z_bajtow(const W &r, int L) { return sw_pismo(sw_na_bajty(r, L)); }

/* ─────────── uczynki wbudowane ─────────── */

inline W sw_b_pierwiastek(const W &x, int L) {
    if (!x.liczbowa()) sw_grzech(L, "Pierwiáſtek dobywá ſię ieno z liczby, nie z: {}.", sw_typ(x));
    if (x.d() < 0) sw_grzech(L, "Pierwiáſtká z liczby vieymney nie dobędźieſz.");
    double r = std::sqrt(x.d());
    if (x.typ() == Typ::Liczba) {
        /* Liczbę całą daje tylko kwadrat liczby całej. Sprawdzamy w liczbach całych, bo powyżej 2^53
         * (double)x gubi cyfry i sqrt(10^16 + 1) wychodzi okrągłe 10^8. */
        auto n = static_cast<unsigned long long>(x.i()), k = static_cast<unsigned long long>(std::llround(r));
        while (k * k > n) k--;
        while ((k + 1) * (k + 1) <= n) k++;
        if (k * k == n) return sw_liczba(static_cast<long long>(k));
    }
    return sw_ulamek(r);
}

inline W sw_b_abs(const W &x, int L) {
    if (x.typ() == Typ::Liczba && x.i() == LLONG_MIN) return sw_ulamek(-static_cast<double>(x.i()));
    if (x.typ() == Typ::Liczba) return sw_liczba(x.i() < 0 ? -x.i() : x.i());
    if (x.typ() == Typ::Ulamek) return sw_ulamek(std::fabs(x.f()));
    sw_grzech(L, "Wártość bezwzględną ma ieno liczbá, nie {}.", sw_typ(x));
}

/* Ułamek bez reszty jako liczba cała; zbyt wielki, by się w niej zmieścić, zostaje ułamkiem. */
inline W sw_ulamek_w_liczbe(double f, int L) {
    if (std::isnan(f) || std::isinf(f))
        sw_grzech(L, "Niewiádomey ániżeli nieſkończoności w liczbę cáłą nie obróciſz.");
    if (f >= -9223372036854775808.0 && f < 9223372036854775808.0) return sw_liczba(static_cast<long long>(f));
    return sw_ulamek(f);
}

inline W sw_b_zaokraglenie(const W &x, int L) {
    if (x.typ() == Typ::Liczba) return x;
    if (x.typ() == Typ::Ulamek) return sw_ulamek_w_liczbe(std::round(x.f()), L);
    sw_grzech(L, "Zaokrąglić możná ieno liczbę, nie {}.", sw_typ(x));
}

inline W sw_b_calkowita(const W &x, int L) {
    if (x.typ() == Typ::Liczba) return x;
    if (x.typ() == Typ::Ulamek) return sw_ulamek_w_liczbe(std::trunc(x.f()), L);
    sw_grzech(L, "Część cáłkowitą ma ieno liczbá, nie {}.", sw_typ(x));
}

inline W sw_b_liczbowa(const W &x, int L) {
    if (x.liczbowa()) return x;
    if (x.typ() == Typ::Pismo) {
        W w = sw_auto(x.pismo().tresc());
        if (w.liczbowa()) return w;
        sw_grzech(L, "„{}” liczbą nie ieſt, choćby ſię zárzekáło.", x.pismo().tresc().c_str());
    }
    sw_grzech(L, "Z rzeczy tákiey ({}) liczby nie wydobędźieſz.", sw_typ(x));
}

inline W sw_b_losowa(const W &a, const W &b, int L) {
    long long x = sw_calk(a, L), y = sw_calk(b, L);
    if (x > y) std::swap(x, y);
    return sw_liczba(std::uniform_int_distribution<long long>(x, y)(Bieg::instancja().los));
}

/* Znak UTF-8 spod `s`: zwraca kod znaku i jego długość w `dl`; -1 dla bajtu, co znakiem nie jest. */
inline int sw_dekoduj(const unsigned char *s, std::size_t n, std::size_t &dl) {
    dl = 1;
    if (s[0] < 0x80) return s[0];
    std::size_t k = (s[0] & 0xE0) == 0xC0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : (s[0] & 0xF8) == 0xF0 ? 4 : 0;
    if (!k || n < k) return -1;
    int cp = s[0] & (0x7F >> k);
    for (std::size_t i = 1; i < k; i++) {
        if ((s[i] & 0xC0) != 0x80) return -1;
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    dl = k;
    return cp;
}

inline void sw_koduj(std::string &out, int cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

/* Wielka (albo mała) para litery z Latin-1 i Latin Extended-A, gdzie leżą litery polskie
 * (ą ć ę ł ń ó ś ź ż), dawne (á é ſ) i sąsiedzkie (ä ö ü č ř…). Bez setlocale: wynik nie zależy
 * od tego, gdzie program puszczono. */
constexpr int sw_wielka(int c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 0x20;
    if (c == 0xFF) return 0x178;
    if (c == 0x131) return 'I';
    if (c == 0x17F) return 'S'; /* ſ */
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return c & 1 ? c - 1 : c;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c & 1 ? c : c - 1;
    return c;
}

constexpr int sw_mala(int c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 0x20;
    if (c == 0x178) return 0xFF;
    if (c == 0x130) return 'i';
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return c & 1 ? c : c + 1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c & 1 ? c + 1 : c;
    return c;
}
static_assert(sw_wielka(0x105) == 0x104 && sw_mala(0x141) == 0x142); /* ą → Ą, Ł → ł */

inline W sw_litery(const W &x, bool wielkie, int L) {
    if (x.typ() != Typ::Pismo) sw_grzech(L, "Litery zmieniáć możná ieno w piśmie, nie w: {}.", sw_typ(x));
    const std::string &d = x.pismo().tresc();
    const auto *s = reinterpret_cast<const unsigned char *>(d.data());
    std::string out;
    std::size_t n = d.size(), i = 0;
    while (i < n) {
        std::size_t dl;
        int stary = sw_dekoduj(s + i, n - i, dl), cp = stary;
        if (cp >= 0) cp = wielkie ? sw_wielka(cp) : sw_mala(cp);
        /* Znak bez pary (emoji, ß, zły bajt) przechodzi bajt w bajt. */
        if (cp == stary) out.append(d, i, dl);
        else sw_koduj(out, cp);
        i += dl;
    }
    return sw_pismo(std::move(out));
}

inline W sw_b_wielkie(const W &x, int L) { return sw_litery(x, true, L); }
inline W sw_b_male(const W &x, int L) { return sw_litery(x, false, L); }

inline bool sw_bialy(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

inline W sw_b_rozbior(const W &x, int) {
    W s = sw_napis(x);
    W w = sw_regestr_nowy();
    std::string_view d = s.pismo().tresc();
    std::size_t n = d.size(), i = 0;
    while (i < n) {
        while (i < n && sw_bialy(d[i])) i++;
        std::size_t a = i;
        while (i < n && !sw_bialy(d[i])) i++;
        if (i > a) sw_wloz(w, sw_auto(d.substr(a, i - a)));
    }
    return w;
}

/* Kawałek pisma bez spacyi po bokach; liczby rozpoznaie sam. */
inline void sw_wloz_kawalek(const W &w, std::string_view d, std::size_t a, std::size_t b) {
    while (a < b && sw_bialy(d[a])) a++;
    while (b > a && sw_bialy(d[b - 1])) b--;
    sw_wloz(w, sw_auto(d.substr(a, b - a)));
}

inline W sw_b_rozciecie(const W &x, const W &sep, int L) {
    W s = sw_napis(x), p = sw_napis(sep);
    std::string_view d = s.pismo().tresc(), q = p.pismo().tresc();
    std::size_t n = d.size(), m = q.size(), a = 0, i = 0;
    if (!m) sw_grzech(L, "Rozćinać przez puſte piſmo nie ſpoſób.");
    W w = sw_regestr_nowy();
    while (i + m <= n) {
        if (d.substr(i, m) == q) {
            sw_wloz_kawalek(w, d, a, i);
            i += m;
            a = i;
        } else {
            i++;
        }
    }
    sw_wloz_kawalek(w, d, a, n);
    return w;
}

inline W sw_skrajny(const W &x, bool najwiekszy, int L) {
    if (x.typ() != Typ::Regestr) sw_grzech(L, "Skráynego elementu ſzuká ſię w regeſtrze, nie w: {}.", sw_typ(x));
    const auto &el = x.regestr().elementy();
    if (el.empty()) sw_grzech(L, "Regeſtr puſty — nie máſz z czego wybieráć.");
    W m = el[0];
    for (std::size_t i = 1; i < el.size(); i++) {
        int c = sw_porownaj(el[i], m, L);
        if (najwiekszy ? c > 0 : c < 0) m = el[i];
    }
    return m;
}

inline W sw_b_max(const W &x, int L) { return sw_skrajny(x, true, L); }
inline W sw_b_min(const W &x, int L) { return sw_skrajny(x, false, L); }

/* Płytka kopia regestru, spisu albo rodu (uczynek wirtualny kopia()); reszta się nie zmienia. */
inline W sw_b_kopia(const W &x, int) {
    if (x.typ() == Typ::Regestr || x.typ() == Typ::Rod || x.typ() == Typ::Spis) return W(x.rzecz()->kopia());
    return x;
}

inline W sw_b_zlacz(const W &x, const W &sep, int L) {
    if (x.typ() != Typ::Regestr) sw_grzech(L, "Złączáć możná ieno regeſtr, nie: {}.", sw_typ(x));
    std::string out;
    W s = sw_napis(sep);
    const auto &el = x.regestr().elementy();
    for (std::size_t i = 0; i < el.size(); i++) {
        if (i) out += s.pismo().tresc();
        sw_fmt(out, el[i], false, 0);
    }
    return sw_pismo(std::move(out));
}

/* ─────────── rodzaje ─────────── */

/* Rodzaje: 0 nicość, 1 liczba, 2 ułamek, 3 pismo, 4 regestr, 5 spis, 6 prawda albo fałsz,
 * 7 liczba całkowita. Rody rozpoznaje sw_jest_rodu. */
inline W sw_jest_typu(const W &a, int rodzaj) {
    switch (rodzaj) {
    case 0: return sw_sad(a.typ() == Typ::Nic);
    case 1: return sw_sad(a.liczbowa());
    case 2: return sw_sad(a.typ() == Typ::Ulamek);
    case 3: return sw_sad(a.typ() == Typ::Pismo);
    case 4: return sw_sad(a.typ() == Typ::Regestr);
    case 5: return sw_sad(a.typ() == Typ::Spis);
    case 6: return sw_sad(a.typ() == Typ::Sad);
    default: return sw_sad(a.typ() == Typ::Liczba);
    }
}

inline W sw_b_rodzaj(const W &a, int) { return sw_pismo(std::string(sw_typ(a))); }

/* ─────────── liczby rzymskie i słowne ─────────── */

inline W sw_rzymskie(const W &a, int L) {
    long long n = sw_calk(a, L);
    if (n < 0) sw_grzech(L, "Rzymiánie liczb vieymnych nie ználi.");
    if (n > 100000) sw_grzech(L, "Liczby {} Rzymiánie nie piſáli — tyle «M» nie zmieśći żadna kártá.", n);
    if (n == 0) return sw_pismo("nulla");
    static constexpr std::array<std::pair<int, std::string_view>, 13> znaki{{{1000, "M"}, {900, "CM"}, {500, "D"},
        {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}}};
    std::string out;
    for (const auto &[wartosc, znak] : znaki)
        while (n >= wartosc) {
            out += znak;
            n -= wartosc;
        }
    return sw_pismo(std::move(out));
}

/* Liczebniki pisane tak, by skryba umiał je przeczytać z powrotem. */
inline constexpr std::array<std::string_view, 10> sw_sl_jedn{"", "ieden", "dwá", "trzy", "cztery", "pięć", "ſześć",
                                                              "ſiedem", "ośiem", "dźiewięć"};
inline constexpr std::array<std::string_view, 10> sw_sl_nast{"dźieśięć", "iedenaśćie", "dwánaśćie", "trzynaśćie",
                                                              "czternaśćie", "piętnaśćie", "ſzesnaśćie",
                                                              "ſiedemnaśćie", "ośiemnaśćie", "dźiewiętnaśćie"};
inline constexpr std::array<std::string_view, 10> sw_sl_dzies{"", "", "dwádźieśćiá", "trzydźieśći", "czterdźieśći",
                                                               "pięćdźieśiąt", "ſześćdźieśiąt", "ſiedemdźieśiąt",
                                                               "ośiemdźieśiąt", "dźiewięćdźieśiąt"};
inline constexpr std::array<std::string_view, 10> sw_sl_setki{"", "ſto", "dwieśćie", "trzyſtá", "czteryſtá",
                                                               "pięćſet", "ſześćſet", "ſiedemſet", "ośiemſet",
                                                               "dźiewięćſet"};
inline constexpr std::array<std::array<std::string_view, 3>, 7> sw_sl_rzedy{{
    {"", "", ""},
    {"tyśiąc", "tyśiące", "tyśięcy"},
    {"milion", "miliony", "milionów"},
    {"miliárd", "miliárdy", "miliárdów"},
    {"bilion", "biliony", "bilionów"},
    {"biliárd", "biliárdy", "biliárdów"},
    {"trylion", "tryliony", "trylionów"},
}};

inline void sw_sl_slowo(std::string &out, std::string_view s) {
    if (s.empty()) return;
    if (!out.empty() && out.back() != ' ') out += ' ';
    out += s;
}

inline W sw_slownie(const W &a, int L) {
    long long x = sw_calk(a, L);
    if (x == 0) return sw_pismo("zero");
    std::string out;
    unsigned long long n = x < 0 ? 0ULL - static_cast<unsigned long long>(x) : static_cast<unsigned long long>(x);
    if (x < 0) out += "minus";
    unsigned long long dziel = 1;
    int rzad = 0;
    while (n / dziel >= 1000) {
        dziel *= 1000;
        rzad++;
    }
    for (; rzad >= 0; rzad--, dziel /= 1000) {
        int t = static_cast<int>(n / dziel % 1000);
        if (!t) continue;
        if (!(rzad > 0 && t == 1)) {
            sw_sl_slowo(out, sw_sl_setki[t / 100]);
            int d = t % 100;
            if (d >= 10 && d < 20) {
                sw_sl_slowo(out, sw_sl_nast[d - 10]);
            } else {
                sw_sl_slowo(out, sw_sl_dzies[d / 10]);
                sw_sl_slowo(out, sw_sl_jedn[d % 10]);
            }
        }
        if (rzad > 0) {
            int j = t % 10, d = t % 100;
            int forma = t == 1 ? 0 : (j >= 2 && j <= 4 && !(d >= 12 && d <= 14)) ? 1 : 2;
            sw_sl_slowo(out, sw_sl_rzedy[rzad][forma]);
        }
    }
    return sw_pismo(std::move(out));
}

/* ─────────── pliki i katalogi ─────────── */

inline W sw_b_istnieje(const W &p, int) {
    W path = sw_napis(p);
    struct stat st;
    return sw_sad(!sw_ma_zero(path) && stat(path.pismo().tresc().c_str(), &st) == 0);
}

inline W sw_b_usun_plik(const W &p, int L) {
    std::string path = sw_sciezka(p, L);
    if (std::remove(path.c_str()) != 0) sw_grzech(L, "Pliku „{}” vſunąć nie podobná: {}.", path, std::strerror(errno));
    return W{};
}

inline W sw_b_katalog(const W &p, int L) {
    std::string d = sw_sciezka(p, L);
    if (d.empty()) sw_grzech(L, "Kátálog o puſtym miániu záłożony być nie może.");
    for (std::size_t i = 1; i <= d.size(); i++) {
        if (i < d.size() && d[i] != '/') continue;
        int r = mkdir(d.substr(0, i).c_str(), 0777);
        int blad = errno;
        if (r != 0 && blad != EEXIST) sw_grzech(L, "Kátálogu „{}” záłożyć nie podobná: {}.", d, std::strerror(blad));
    }
    if (!sw_jest_katalogiem(d)) sw_grzech(L, "„{}” ſtoi iuż ná tym mieyſcu, á kátálogiem nie ieſt.", d);
    return W{};
}

inline W sw_b_przenies(const W &a, const W &b, int L) {
    std::string z = sw_sciezka(a, L), dokad = sw_sciezka(b, L);
    if (std::rename(z.c_str(), dokad.c_str()) != 0)
        sw_grzech(L, "Pliku „{}” do „{}” przenieść nie podobná: {}.", z, dokad, std::strerror(errno));
    return W{};
}

inline W sw_b_zawartosc(const W &p, int L) {
    std::string path = sw_sciezka(p, L);
    Katalog katalog(path);
    if (!katalog) sw_grzech(L, "Kátálogu „{}” przeyrzeć nie podobná: {}.", path, std::strerror(errno));
    W w = sw_regestr_nowy();
    for (auto &m : katalog.miana()) sw_wloz(w, sw_pismo(std::move(m)));
    return w;
}

/* ─────────── początek i koniec ─────────── */

#if defined(_WIN32)
/* Konsola po ludzku: UTF-8 á końce wierſzów po iednym «\n», iáko na Linuxie. */
inline int sw_konsola_utf8() {
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
    /* Kody ANSI (0xFFFFFFF5 to STD_OUTPUT_HANDLE): bez tego conhost wydrukowałby
       «←[2J» zamiast wymazać. Stare konstytucje — puste wiersze, widać wędrowców. */
    void *uchwyt = GetStdHandle(0xFFFFFFF5ul);
    unsigned long tryb = 0;
    if (uchwyt && GetConsoleMode(uchwyt, &tryb)) return SetConsoleMode(uchwyt, tryb | 0x0004) ? 1 : 2;
    return 0;
}
#endif

/* Słowa, z którymi program wywołano (bez miana samego programu). */
inline W sw_b_slowa_wywolania(int) {
    W w = sw_regestr_nowy();
    for (const auto &s : Bieg::instancja().slowa) sw_wloz(w, sw_auto(s));
    return w;
}

[[noreturn]] inline void sw_zakoncz(const W &kod, int L) {
    long long k = sw_calk(kod, L);
    std::fflush(stdout);
    std::exit(static_cast<int>(k & 255));
}

/* Obwieszczenie klątwy, której nikt nie zdjął. */
inline void sw_obwiesc_grzech(const Klatwa &k) {
    std::fflush(stdout);
    bool kolor = isatty(2);
    int w = k.wiersz();
    std::string out = kolor ? "\x1b[1;31m" : "";
    if (w >= SW_WIERSZE_PISMA)
        out += sklad("Grzech śmiertelny w „{}”, wierſzu {}:", sw_pisma[w / SW_WIERSZE_PISMA], w % SW_WIERSZE_PISMA);
    else
        out += sklad("Grzech śmiertelny w wierſzu {}:", w);
    out += kolor ? "\x1b[0m " : " ";
    out += k.kazanie();
    out += '\n';
    std::fwrite(out.data(), 1, out.size(), stderr);
}

/* Bieg całego programu: przygotowuje bieg, puszcza pismo Waszmości (lambda) i łapie, co spadło. */
inline int sw_bieg(int argc, char **argv, const std::function<void()> &pismo) {
    Bieg &bieg = Bieg::instancja();
#if defined(_WIN32)
    bieg.ekran = sw_konsola_utf8();
#else
    if (isatty(1)) bieg.ekran = 1; /* rura á plik zostaią czyste */
#endif
    bieg.start(argc, argv);
    try {
        pismo();
    } catch (const Klatwa &k) {
        sw_obwiesc_grzech(k);
        return 1;
    } catch (const std::bad_alloc &) {
        std::fflush(stdout);
        std::fputs("Pamięci zábrákło — ſkárbiec Rzeczypoſpolitey pusty.\n", stderr);
        return 1;
    }
    std::fflush(stdout);
    return 0;
}

} // namespace sarmata

using namespace sarmata;
