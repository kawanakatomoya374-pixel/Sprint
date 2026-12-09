// A small C++ API for the cxxgen test: classes, overloads, std::string, references, exceptions, namespaces, enums.
#pragma once
#include <cstdint>
#include <stdexcept>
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

double clamp(double v, double lo, double hi);
std::string greet(const std::string &who);
int sum_to(int n);
bool is_even(int64_t v);
const char *version();
int fill_squares(int *out, int n);   // writes n squares into out

}  // namespace geo
