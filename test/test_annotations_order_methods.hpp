// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// For test_annotations_order.cpp and compile_fail_annotations_order.cpp.

#ifndef BOOST_OPENMETHOD_TEST_ANNOTATIONS_ORDER_METHODS_HPP
#define BOOST_OPENMETHOD_TEST_ANNOTATIONS_ORDER_METHODS_HPP

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>

#include <string>

#include "test_annotations_order_classes.hpp"

namespace zoo {

[[=boost::openmethod::annotations::method]]
inline std::string poke(boost::openmethod::virtual_ptr<Animal> animal) {
    return boost::openmethod::annotations::method_of<>::fn(animal);
}

} // namespace zoo

#endif
