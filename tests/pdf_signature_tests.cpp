// SPDX-License-Identifier: LGPL-3.0-only
#include "pdf_signature.hpp"
#include <iostream>
using darkelf::pdf::has_pdf_signature;
static_assert(has_pdf_signature("%PDF-1.7"));
static_assert(has_pdf_signature("%PDF-2.0"));
static_assert(!has_pdf_signature("<html>forbidden</html>"));
static_assert(!has_pdf_signature("PK\003\004"));
static_assert(!has_pdf_signature(""));
static_assert(!has_pdf_signature("%PD"));
int main(){std::cout<<"PDF signature fixtures passed\n";}
