#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../runtime/dictionary_loader.h"
#include <cassert>
#include <iostream>

void scopes() {
    const std::string json = R"({"products":{"EmberGen":{"translations":{"Amount":"count"},"templates":{"Frame %d":"ember %d"}},"GeoGen":{"translations":{"Amount":"strength"}}},"translations":{"Shared":"common","Amount":"default"},"templates":{"Frame %d":"frame %d"}})";
    EmberGenChineseJson::DictionaryDocument ember, geo, plain;
    assert(EmberGenChineseJson::Parser(json).parseDictionaryDocument(ember,"EmberGen"));
    assert(EmberGenChineseJson::Parser(json).parseDictionaryDocument(geo,"GeoGen"));
    assert(EmberGenChineseJson::Parser(json).parseDictionaryDocument(plain));
    assert(ember.translations.at("Amount") == "count" && ember.templates.at("Frame %d") == "ember %d");
    assert(geo.translations.at("Amount") == "strength" && geo.templates.at("Frame %d") == "frame %d");
    assert(plain.translations.at("Amount") == "default" && ember.translations.at("Shared") == "common");
    for (const auto* invalid : {
        R"({"translations":{},"products":{"GeoGen":{},"GeoGen":{}}})",
        R"({"translations":{},"products":{},"products":{}})",
        R"({"translations":{},"products":{"EmberGen":{"translations":{},"translations":{}}}})",
        R"({"translations":{},"products":{"Other":{"translations":{"broken":42}}}})",
        R"({"translations":{},"products":[]})"}) {
        assert(!EmberGenChineseJson::Parser(invalid).parseDictionaryDocument(ember,"EmberGen"));
        assert(ember.translations.at("Amount") == "count");
    }
    std::cout << "PASS: product overrides independent of JSON order, default fallback, templates, malformed and duplicate rejection\n";
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    scopes();
    const std::filesystem::path root(argv[1]);
    std::filesystem::path archive;
    const auto archiveRoot = root / "shared/build/archive";
    if (std::filesystem::exists(archiveRoot)) for (const auto& entry : std::filesystem::directory_iterator(archiveRoot)) {
        if (entry.is_directory() && entry.path().filename().string().find("dictionaries-before-suite-") == 0 &&
            entry.path() > archive) archive = entry.path();
    }
    for (const auto* product : {"EmberGen","GeoGen","IlluGen","LiquiGen"}) {
        const auto current = JangaFXDictionary::load(root / "shared/dictionaries",product);
        assert(current.directoryAvailable && current.loaded == 1 && current.rejected == 0);
        assert(!current.document.translations.empty() && !current.document.templates.empty());
        if (!archive.empty()) {
            const auto old = JangaFXDictionary::load(archive / product);
            assert(old.loaded && !old.rejected);
            for (const auto& item : old.document.translations)
                assert(current.document.translations.at(item.first) == item.second);
            for (const auto& item : old.document.templates)
                assert(current.document.templates.at(item.first) == item.second);
        }
        std::cout << "PASS: " << product << " shared file, all previous translations and templates preserved\n";
    }
}
