#include "shapes.hpp"
#include <algorithm>
#include <cmath>

namespace geo {
static int g_points = 0;
static int g_live = 0;
static int64_t g_next_id = 100;

Point::Point() : x_(0), y_(0) { g_points++; g_live++; }
Point::Point(double x, double y) : x_(x), y_(y) { g_points++; g_live++; }
Point::~Point() { g_live--; }
int Point::live() { return g_live; }
double Point::x() const { return x_; }
double Point::y() const { return y_; }
void Point::move(double dx, double dy) { x_ += dx; y_ += dy; }
double Point::dist(const Point &o) const { return std::hypot(x_ - o.x_, y_ - o.y_); }
Point Point::plus(const Point &o) const { return Point(x_ + o.x_, y_ + o.y_); }
Point Point::origin() { return Point(); }
int Point::count() { return g_points; }

Shape::Shape(const std::string &name, double area) : name_(name), area_(area), id_(g_next_id++) {}
Shape::~Shape() {}
const std::string &Shape::name() const { return name_; }
void Shape::rename(const std::string &n) { name_ = n; }
double Shape::area() const { return area_; }
double Shape::scaled(double k) const { return area() * k; }
int64_t Shape::id() const { return id_; }
bool Shape::bigger_than(const Shape &o) const { return area() > o.area(); }
Point *Shape::center() { return &center_; }
void Shape::set_center(const Point &p) { center_ = p; }
std::string Shape::describe() const { return name_ + "#" + std::to_string(id_) + " area=" + std::to_string(static_cast<int>(area())); }
void Shape::check(int v) const { if (v < 0) throw std::invalid_argument("negative value: " + std::to_string(v)); }
int Shape::add(int a, int b) const { return a + b; }
double Shape::add(double a, double b) const { return a + b + 0.5; }
int Shape::add(int a, int b, int c) const { return a + b + c; }
unsigned char Shape::flags() const { return 200; }
Kind Shape::kind() const { return Kind::Rect; }
Color Shape::color() const { return Blue; }

Circle::Circle(double r) : Shape("circle", 0), r_(r) {}
double Circle::radius() const { return r_; }
double Circle::area() const { return 3.0 * r_ * r_; }

std::vector<Point> path(int n) { std::vector<Point> v; for (int i = 0; i < n; i++) v.push_back(Point(i, i * i)); return v; }
Point centroid(const std::vector<Point> &pts) {
    double sx = 0, sy = 0;
    for (const auto &p : pts) { sx += p.x(); sy += p.y(); }
    return pts.empty() ? Point() : Point(sx / pts.size(), sy / pts.size());
}
std::vector<Point *> shift_all(const std::vector<Point *> &pts, double dx) { for (auto *p : pts) p->move(dx, 0); return pts; }
std::map<std::string, Point> named_points(const std::vector<std::string> &names) {
    std::map<std::string, Point> m;
    double i = 0;
    for (auto &n : names) m.emplace(n, Point(i++, 0));
    return m;
}

std::optional<double> safe_div(double a, double b) { if (b == 0) return std::nullopt; return a / b; }
std::optional<std::string> find_name(int id) { if (id == 1) return std::string("one"); return std::nullopt; }
std::optional<Point> maybe_point(bool yes) { if (!yes) return std::nullopt; return Point(5, 6); }
int or_default(std::optional<int> v, int d) { return v ? *v : d; }
std::pair<int, std::string> parse_pair(const std::string &s) { return {static_cast<int>(s.size()), s + "!"}; }
std::pair<double, double> minmax(double a, double b) { return a < b ? std::make_pair(a, b) : std::make_pair(b, a); }
double pair_sum(std::pair<int, double> p) { return p.first + p.second; }

static int g_nodes = 0;
static std::shared_ptr<Node> g_kept;
Node::Node(int v) : v_(v) { g_nodes++; }
Node::~Node() { g_nodes--; }
int Node::value() const { return v_; }
void Node::set(int v) { v_ = v; }
long Node::use_count() const { return g_kept && g_kept.get() == this ? g_kept.use_count() : 0; }
std::shared_ptr<Node> make_node(int v) { return std::make_shared<Node>(v); }
std::shared_ptr<Node> keep_node(std::shared_ptr<Node> n) { g_kept = n; return n; }
std::shared_ptr<Node> kept_node() { return g_kept; }
int node_sum(const std::shared_ptr<Node> &a, const std::shared_ptr<Node> &b) { return a->value() + b->value(); }
std::unique_ptr<Node> make_unique_node(int v) { return std::make_unique<Node>(v); }
int consume_node(std::unique_ptr<Node> n) { return n->value() * 10; }
void drop_kept() { g_kept.reset(); }
int live_nodes() { return g_nodes; }

double clamp(double v, double lo, double hi) { return std::min(std::max(v, lo), hi); }
std::string greet(const std::string &who) { return "hello, " + who; }
int sum_to(int n) { int s = 0; for (int i = 1; i <= n; i++) s += i; return s; }
bool is_even(int64_t v) { return v % 2 == 0; }
const char *version() { return "geo 1.0"; }
int fill_squares(int *out, int n) { for (int i = 0; i < n; i++) out[i] = i * i; return n; }
std::vector<double> linspace(double a, double b, int n) {
    std::vector<double> v;
    for (int i = 0; i < n; i++) v.push_back(n == 1 ? a : a + (b - a) * i / (n - 1));
    return v;
}
double total(const std::vector<double> &v) { double s = 0; for (double x : v) s += x; return s; }
std::vector<std::string> split_words(const std::string &s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) { if (c == ' ') { if (!cur.empty()) out.push_back(cur); cur.clear(); } else cur += c; }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
std::string join_words(const std::vector<std::string> &w, const std::string &sep) {
    std::string r;
    for (size_t i = 0; i < w.size(); i++) { if (i) r += sep; r += w[i]; }
    return r;
}
std::vector<int> evens(const std::vector<int> &v) { std::vector<int> o; for (int x : v) if (x % 2 == 0) o.push_back(x); return o; }
std::map<std::string, int> word_count(const std::vector<std::string> &w) { std::map<std::string, int> m; for (auto &x : w) m[x]++; return m; }
int sum_map(const std::map<int, double> &m) { double s = 0; for (auto &kv : m) s += kv.first * kv.second; return static_cast<int>(s); }
std::map<int, std::string> index_names(const std::vector<std::string> &names) { std::map<int, std::string> m; for (size_t i = 0; i < names.size(); i++) m[static_cast<int>(i)] = names[i]; return m; }
std::vector<bool> flip(const std::vector<bool> &b) { std::vector<bool> o; for (bool x : b) o.push_back(!x); return o; }
static std::function<void(int)> g_ping;
double apply_fn(std::function<double(double)> f, double x) { return f ? f(x) * 2 : -1; }
int each_word(const std::vector<std::string> &w, const std::function<bool(const std::string &, int)> &fn) {
    int c = 0;
    for (size_t i = 0; i < w.size(); i++) { if (!fn(w[i], static_cast<int>(i))) break; c++; }
    return c;
}
void on_ping(std::function<void(int)> cb) { g_ping = cb; }
void ping(int v) { if (g_ping) g_ping(v); }
std::string_view sv_name() { return "geo"; }
std::set<int> uniq(const std::vector<int> &v) { return std::set<int>(v.begin(), v.end()); }
int set_sum(const std::set<std::string> &s) { int n = 0; for (auto &x : s) n += static_cast<int>(x.size()); return n; }
std::tuple<int, double, std::string> make_tup(int a) { return {a, a / 2.0, std::string("t") + std::to_string(a)}; }
double tup_sum(const std::tuple<int, double, bool> &t) { return std::get<0>(t) + std::get<1>(t) + (std::get<2>(t) ? 100 : 0); }
std::string describe(const Num &v) {
    if (auto p = std::get_if<int>(&v)) return "int " + std::to_string(*p);
    if (auto d = std::get_if<double>(&v)) return "double " + std::to_string(static_cast<int>(*d * 10));
    return "str " + std::get<std::string>(v);
}
Num pick(int which) { if (which == 0) return 7; if (which == 1) return 2.5; return std::string("x"); }
int swim_score(const Swimmer &s) { return s.fins() * 10; }
int fly_score(Flyer *f) { return f->wings() * 100; }
Swimmer *as_swimmer(Duck *d) { return d; }
Stack<int> make_stack(int n) { Stack<int> s; for (int i = 0; i < n; i++) s.push(i * i); return s; }
}  // namespace geo
