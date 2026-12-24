#include "token_macros.hpp"
#include <boost/openmethod/initialize.hpp>
#include <iostream>

struct Node { virtual ~Node() {} virtual int value() const = 0; };
struct Variable : Node {
    Variable(int value) : v(value) {}
    int value() const override { return v; }
    int v;
};
struct Plus : Node {
    Plus(const Node& left, const Node& right) : left(left), right(right) {}
    int value() const override { return left.value() + right.value(); }
    const Node& left; const Node& right;
};
struct Times : Node {
    Times(const Node& left, const Node& right) : left(left), right(right) {}
    int value() const override { return left.value() * right.value(); }
    const Node& left; const Node& right;
};

using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_ptr;

declare_method!(auto postfix(virtual_ptr<const Node> node, std::ostream& os) -> void);

override_method!{
    auto postfix(virtual_ptr<const Variable> var, std::ostream& os) -> void {
        os << var->v;
    }
};

override_method!{
    auto postfix(virtual_ptr<const Plus> plus, std::ostream& os) -> void {
        postfix(plus->left, os);
        os << ' ';
        postfix(plus->right, os);
        os << " +";
    }
};

override_method!{
    void postfix(virtual_ptr<const Times> times, std::ostream& os) {
        postfix(times->left, os);
        os << ' ';
        postfix(times->right, os);
        os << " *";
    }
};

BOOST_OPENMETHOD_CLASSES(Node, Variable, Plus, Times);

int main() {
    boost::openmethod::initialize();
    Variable a{2}, b{3}, c{4};
    Plus d{a, b}; Times e{d, c};
    postfix(e, std::cout);
    std::cout << " = " << e.value() << "\n"; // 2 3 + 4 * = 20
}
