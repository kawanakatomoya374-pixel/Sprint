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

double clamp(double v, double lo, double hi) { return std::min(std::max(v, lo), hi); }
std::string greet(const std::string &who) { return "hello, " + who; }
int sum_to(int n) { int s = 0; for (int i = 1; i <= n; i++) s += i; return s; }
bool is_even(int64_t v) { return v % 2 == 0; }
const char *version() { return "geo 1.0"; }
int fill_squares(int *out, int n) { for (int i = 0; i < n; i++) out[i] = i * i; return n; }
}  // namespace geo
