// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Build with:
//
//     g++-16 -std=c++26 -freflection -I../../include -I$BOOST_SRC_DIR
//         ast.cpp

#include "annotations.hpp"
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/macros.hpp>
#include <iostream>

namespace ast {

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
struct BigPlus : Plus { using Plus::Plus; };

} // namespace ast

namespace app {

using namespace ast;
using boost::openmethod::method_of;
using boost::openmethod::next;
using boost::openmethod::open_method;
using boost::openmethod::overrides;
using boost::openmethod::virtual_ptr;

[[=open_method]]
void postfix(virtual_ptr<const Node> node, std::ostream& os) {
    return method_of<^^node>::fn(node, os);
}

[[=overrides(^^app, "postfix")]]
void postfix_(virtual_ptr<const Variable> var, std::ostream& os) {
    os << var->v;
}

[[=overrides(^^app, "postfix")]]
void postfix_(virtual_ptr<const Plus> plus, std::ostream& os) {
    postfix(plus->left, os);
    os << ' ';
    postfix(plus->right, os);
    os << " +";
}

[[=overrides(^^app, "postfix")]]
void postfix_(virtual_ptr<const Times> times, std::ostream& os) {
    postfix(times->left, os);
    os << ' ';
    postfix(times->right, os);
    os << " *";
}

[[=overrides(^^app, "postfix")]]
void postfix_(virtual_ptr<const BigPlus> plus, std::ostream& os) {
    os << '[';
    next<^^plus>(plus, os);
    os << ']';
}

BOOST_OPENMETHOD_CLASSES(Node, Variable, Plus, Times, BigPlus);

[[maybe_unused]] static boost::openmethod::register_overriders<^^app> overriders;

} // namespace app

int main() {
    boost::openmethod::initialize();
    ast::Variable a{2}, b{3}, c{4};
    ast::Plus d{a, b}; ast::Times e{d, c}; ast::BigPlus f{a, e};
    app::postfix(e, std::cout);
    std::cout << " = " << e.value() << "\n"; // 2 3 + 4 * = 20
    app::postfix(f, std::cout);
    std::cout << " = " << f.value() << "\n"; // [2 2 3 + 4 * +] = 22
}
