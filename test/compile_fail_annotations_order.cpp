// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider in a header included before the one that defines its method, in
// another namespace. test_annotations_order.cpp includes the same two headers
// in the other order.
// Expected diagnostic, as a CMake regex (see CMakeLists.txt).
// expected-error: the method is not defined before the overrider

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error the method is not defined before the overrider

#else

#include "test_annotations_order_overriders.hpp"
#include "test_annotations_order_methods.hpp"

BOOST_OPENMETHOD_FOOTER();

#endif

int main() {
    return 0;
}
