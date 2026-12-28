// SPDX-License-Identifier: LGPL-3.0-only
#include "rss_directory.hpp"
#include <set>
#include <iostream>
#include <iterator>
int main(){
    using namespace darkelf::rss;
    std::set<std::string_view> urls,categories;
    int starters=0;
    for(const auto &entry:directory){
        if(entry.name.empty()||entry.category.empty()||!entry.url.starts_with("https://")||
           entry.url.find_first_of(" \r\n\t#")!=std::string_view::npos||!urls.insert(entry.url).second)return 1;
        categories.insert(entry.category);
        if(entry.starter)++starters;
    }
    if(urls.size()<50||categories.size()<10||starters<5||starters>12)return 2;
    std::cout<<urls.size()<<" unique feed URLs, "<<categories.size()<<" categories, "<<starters<<" starter feeds\n";
}
