// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// For test_annotations_order.cpp and compile_fail_annotations_order.cpp.

#ifndef BOOST_OPENMETHOD_TEST_ANNOTATIONS_ORDER_CLASSES_HPP
#define BOOST_OPENMETHOD_TEST_ANNOTATIONS_ORDER_CLASSES_HPP

namespace zoo {

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

} // namespace zoo

#endif
