// crude_json::value::parse() on untrusted text, then dump/re-parse, copy, and const lookups
// on whatever shape the document has (crude_json.h: const lookups return null on another type).
#include <crude_json.h>
#include <cstdint>
#include <cstddef>
#include <string>

static void Walk(const crude_json::value& v, int depth)
{
    if (depth > 64)
        return;
    (void)v["nodes"]; (void)v["x"]; (void)v[0]; (void)v[1];
    (void)v.contains("view"); (void)v.find("selection");
    switch (v.type())
    {
        case crude_json::type_t::object:
            for (auto& kv : v.get<crude_json::object>())
                Walk(kv.second, depth + 1);
            break;
        case crude_json::type_t::array:
            for (auto& e : v.get<crude_json::array>())
                Walk(e, depth + 1);
            break;
        case crude_json::type_t::string:  (void)v.get<crude_json::string>().size(); break;
        case crude_json::type_t::number:  (void)v.get<crude_json::number>(); break;
        case crude_json::type_t::boolean: (void)v.get<crude_json::boolean>(); break;
        default: break;
    }
    (void)v.get_ptr<crude_json::object>(); (void)v.get_ptr<crude_json::number>();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    std::string input(reinterpret_cast<const char*>(data), size);
    crude_json::value v = crude_json::value::parse(input);
    if (v.is_discarded())
        return 0;
    std::string compact = v.dump();
    std::string pretty  = v.dump(2);
    (void)crude_json::value::parse(compact);
    (void)crude_json::value::parse(pretty);
    crude_json::value copy = v;
    Walk(copy, 0);
    return 0;
}
