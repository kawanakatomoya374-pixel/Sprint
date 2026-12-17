// A small C++ API for the cxxgen test: classes, overloads, std::string, references, exceptions, namespaces, enums.
#pragma once
#include <functional>
#include <string_view>
#include <cstdint>
#include <stdexcept>
#include <map>
#include <set>
#include <tuple>
#include <variant>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <vector>

namespace geo {

enum class Kind { Circle = 1, Rect = 2 };
enum Color { Red, Green = 5, Blue };

class Point {
public:
    Point();
    Point(double x, double y);
    ~Point();
    double x() const;
    double y() const;
    void move(double dx, double dy);
    double dist(const Point &other) const;
    Point plus(const Point &other) const;
    static Point origin();
    static int count();
    static int live();
private:
    double x_, y_;
};

class Shape {
public:
    Shape(const std::string &name, double area);
    virtual ~Shape();
    const std::string &name() const;
    void rename(const std::string &n);
    virtual double area() const;
    double scaled(double k) const;
    int64_t id() const;
    bool bigger_than(const Shape &o) const;
    Point *center();
    void set_center(const Point &p);
    std::string describe() const;
    void check(int v) const;   // throws std::invalid_argument when v < 0
    int add(int a, int b) const;
    double add(double a, double b) const;
    int add(int a, int b, int c) const;
    unsigned char flags() const;
    Kind kind() const;
    Color color() const;
private:
    std::string name_;
    double area_;
    Point center_;
    int64_t id_;
};

class Circle : public Shape {
public:
    explicit Circle(double r);
    double radius() const;
    double area() const override;
private:
    double r_;
};

std::vector<Point> path(int n);
Point centroid(const std::vector<Point> &pts);
std::vector<Point *> shift_all(const std::vector<Point *> &pts, double dx);
std::map<std::string, Point> named_points(const std::vector<std::string> &names);

std::optional<double> safe_div(double a, double b);
std::optional<std::string> find_name(int id);
std::optional<Point> maybe_point(bool yes);
int or_default(std::optional<int> v, int d);
std::pair<int, std::string> parse_pair(const std::string &s);
std::pair<double, double> minmax(double a, double b);
double pair_sum(std::pair<int, double> p);

class Node {
public:
    Node(int v);
    ~Node();
    int value() const;
    void set(int v);
    long use_count() const;
private:
    int v_;
};
std::shared_ptr<Node> make_node(int v);
std::shared_ptr<Node> keep_node(std::shared_ptr<Node> n);   // remembers it
std::shared_ptr<Node> kept_node();
int node_sum(const std::shared_ptr<Node> &a, const std::shared_ptr<Node> &b);
std::unique_ptr<Node> make_unique_node(int v);
int consume_node(std::unique_ptr<Node> n);
void drop_kept();
int live_nodes();

double clamp(double v, double lo, double hi);
std::string greet(const std::string &who);
int sum_to(int n);
bool is_even(int64_t v);
const char *version();
int fill_squares(int *out, int n);
std::vector<double> linspace(double a, double b, int n);
double total(const std::vector<double> &v);
std::vector<std::string> split_words(const std::string &s);
std::string join_words(const std::vector<std::string> &w, const std::string &sep);
std::vector<int> evens(const std::vector<int> &v);
std::map<std::string, int> word_count(const std::vector<std::string> &w);
int sum_map(const std::map<int, double> &m);
std::map<int, std::string> index_names(const std::vector<std::string> &names);
std::vector<bool> flip(const std::vector<bool> &b);   // writes n squares into out

constexpr int kBase = 10;
constexpr int kFlagA = 1 << 0;
constexpr int kFlagB = 1 << 2;

struct Acc {
    double x;
    int n = 0;
    explicit Acc(double v = 0) : x(v) {}
    Acc operator+(const Acc &o) const { return Acc(x + o.x); }
    bool operator==(const Acc &o) const { return x == o.x; }
    Acc &operator+=(const Acc &o) { x += o.x; return *this; }
    double operator()(double k) const { return x * k; }
    Acc operator<<(int s) const { return Acc(x * (1 << s)); }
    int mix(int a = kBase * 2, int f = kFlagA | kFlagB) const { return a + f; }
};
double apply_fn(std::function<double(double)> f, double x);
int each_word(const std::vector<std::string> &w, const std::function<bool(const std::string &, int)> &fn);
void on_ping(std::function<void(int)> cb);
void ping(int v);
std::string_view sv_name();

std::set<int> uniq(const std::vector<int> &v);
int set_sum(const std::set<std::string> &s);

std::tuple<int, double, std::string> make_tup(int a);
double tup_sum(const std::tuple<int, double, bool> &t);

using Num = std::variant<int, double, std::string>;
std::string describe(const Num &v);
Num pick(int which);

class Flyer { public: virtual ~Flyer() {} virtual int wings() const { return 2; } int fly_height = 3; };
class Swimmer { public: virtual ~Swimmer() {} virtual int fins() const { return 4; } int depth(int d = 1) const { return d * 5; } };
class Duck : public Flyer, public Swimmer { public: int fins() const override { return 6; } int legs() const { return 2; } };
int swim_score(const Swimmer &s);
int fly_score(Flyer *f);
Swimmer *as_swimmer(Duck *d);

template <typename T, int N = 4>
class Stack {
public:
    Stack() {}
    void push(T v) { items_.push_back(v); }
    T pop() { T v = items_.back(); items_.pop_back(); return v; }
    int size() const { return static_cast<int>(items_.size()); }
    T top_or(T dflt) const { return items_.empty() ? dflt : items_.back(); }
    Stack<T, N> copy() const { return *this; }
private:
    std::vector<T> items_;
};
template <typename T> T twice(T v) { return v + v; }
Stack<int> make_stack(int n);

}  // namespace geo
