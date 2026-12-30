#pragma once
#include <iostream>
#include <stdexcept>
// Each UTF-8 field is framed with its byte count, so page text can contain newlines.
namespace wire {
inline std::size_t number(std::size_t maximum) {
    std::string line;
    if (!std::getline(std::cin,line) || line.empty() || line.size()>10 ||
        line.find_first_not_of("0123456789")!=std::string::npos)
        throw std::invalid_argument("Invalid input header");
    const auto n = std::stoull(line);
    if (n>maximum) throw std::invalid_argument("Input limit exceeded");
    return static_cast<std::size_t>(n);
}
inline std::string field(std::size_t& remaining) {
    const auto n = number(remaining);
    std::string text(n,'\0');
    if (!std::cin.read(text.data(),n) || text.find('\0')!=std::string::npos)
        throw std::invalid_argument("Invalid or truncated input");
    remaining -= n;
    return text;
}
}
