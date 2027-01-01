// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// For test_annotations_order.cpp and compile_fail_annotations_order.cpp. This
// header needs the method, and does not include the header that defines it.

#ifndef BOOST_OPENMETHOD_TEST_ANNOTATIONS_ORDER_OVERRIDERS_HPP
#define BOOST_OPENMETHOD_TEST_ANNOTATIONS_ORDER_OVERRIDERS_HPP

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>

#include <string>

#include "test_annotations_order_classes.hpp"

namespace app {

[[=boost::openmethod::annotations::override("poke")]]
inline std::string poke_dog(boost::openmethod::virtual_ptr<zoo::Dog>) {
    return "bark";
}

} // namespace app

#endif
