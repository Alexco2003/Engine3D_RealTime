#ifndef XML_PARSER_H
#define XML_PARSER_H

#include <glm/glm.hpp>

#include <cctype>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

// Represents a single XML element (tag name, attributes, and nested children)
struct XmlElement {
    std::string tag;
    std::unordered_map<std::string, std::string> attributes;
    std::vector<std::unique_ptr<XmlElement>> children;

    bool HasAttribute(const std::string& key) const {
        return attributes.find(key) != attributes.end();
    }

    std::string GetString(const std::string& key, const std::string& defaultVal = "") const {
        auto it = attributes.find(key);
        return (it != attributes.end()) ? it->second : defaultVal;
    }

    float GetFloat(const std::string& key, float defaultVal = 0.0f) const {
        auto it = attributes.find(key);
        if (it == attributes.end()) return defaultVal;
        try { return std::stof(it->second); }
        catch (...) { return defaultVal; }
    }

    int GetInt(const std::string& key, int defaultVal = 0) const {
        auto it = attributes.find(key);
        if (it == attributes.end()) return defaultVal;
        try { return std::stoi(it->second); }
        catch (...) { return defaultVal; }
    }

    bool GetBool(const std::string& key, bool defaultVal = false) const {
        auto it = attributes.find(key);
        if (it == attributes.end()) return defaultVal;
        return (it->second == "true" || it->second == "1" || it->second == "yes");
    }

    // Parses space-separated 3D vectors like "1.0 2.5 -3.0"
    glm::vec3 GetVec3(const std::string& key, const glm::vec3& defaultVal = glm::vec3(0.0f)) const {
        auto it = attributes.find(key);
        if (it == attributes.end()) return defaultVal;
        std::istringstream iss(it->second);
        glm::vec3 v = defaultVal;
        iss >> v.x >> v.y >> v.z;
        return v;
    }

    // Finds the first direct child element with the given tag name
    const XmlElement* FindChild(const std::string& childTag) const {
        for (const auto& child : children) {
            if (child->tag == childTag)
                return child.get();
        }
        return nullptr;
    }
};

// Lightweight recursive-descent XML parser for our custom 3D scene format
class XmlParser {
public:
    static std::unique_ptr<XmlElement> ParseFile(const std::string& filepath) {
        std::ifstream file(filepath);
        if (!file.is_open()) {
            std::cout << "ERROR::XML::Failed to open file: " << filepath << std::endl;
            return nullptr;
        }
        std::stringstream ss;
        ss << file.rdbuf();
        std::string content = ss.str();

        XmlParser parser(content);
        return parser.parseDocument();
    }

private:
    const std::string& src;
    size_t pos = 0;

    explicit XmlParser(const std::string& text) : src(text), pos(0) {}

    bool eof() const { return pos >= src.size(); }

    void skipWhitespaceAndNoise() {
        while (!eof()) {
            // Skip spaces, tabs, newlines
            while (!eof() && std::isspace(static_cast<unsigned char>(src[pos]))) {
                ++pos;
            }
            // Skip XML comments <!-- ... -->
            if (startsWith("<!--")) {
                size_t end = src.find("-->", pos + 4);
                pos = (end == std::string::npos) ? src.size() : end + 3;
                continue;
            }
            // Skip XML processing instructions <?xml ... ?>
            if (startsWith("<?")) {
                size_t end = src.find("?>", pos + 2);
                pos = (end == std::string::npos) ? src.size() : end + 2;
                continue;
            }
            break;
        }
    }

    bool startsWith(const std::string& prefix) const {
        return pos + prefix.size() <= src.size() && src.compare(pos, prefix.size(), prefix) == 0;
    }

    std::string parseIdentifier() {
        size_t start = pos;
        while (!eof() && (std::isalnum(static_cast<unsigned char>(src[pos])) ||
                          src[pos] == '_' || src[pos] == '-' || src[pos] == ':')) {
            ++pos;
        }
        return src.substr(start, pos - start);
    }

    std::string parseQuotedString() {
        if (eof() || (src[pos] != '"' && src[pos] != '\''))
            return "";
        char quote = src[pos++];
        size_t start = pos;
        while (!eof() && src[pos] != quote) {
            ++pos;
        }
        std::string val = src.substr(start, pos - start);
        if (!eof() && src[pos] == quote)
            ++pos;
        return val;
    }

    std::unique_ptr<XmlElement> parseDocument() {
        skipWhitespaceAndNoise();
        if (eof() || src[pos] != '<')
            return nullptr;
        return parseElement();
    }

    std::unique_ptr<XmlElement> parseElement() {
        skipWhitespaceAndNoise();
        if (eof() || src[pos] != '<' || startsWith("</"))
            return nullptr;

        ++pos; // consume '<'
        auto elem = std::make_unique<XmlElement>();
        elem->tag = parseIdentifier();
        if (elem->tag.empty())
            return nullptr;

        // Parse attributes until '>' or '/>'
        while (!eof()) {
            skipWhitespaceAndNoise();
            if (startsWith("/>")) {
                pos += 2; // Self-closing tag
                return elem;
            }
            if (!eof() && src[pos] == '>') {
                ++pos; // End of opening tag
                break;
            }

            std::string attrName = parseIdentifier();
            if (attrName.empty())
                break;

            skipWhitespaceAndNoise();
            if (!eof() && src[pos] == '=') {
                ++pos;
                skipWhitespaceAndNoise();
                elem->attributes[attrName] = parseQuotedString();
            }
        }

        // Parse nested child elements until matching </tag>
        while (!eof()) {
            skipWhitespaceAndNoise();
            if (startsWith("</")) {
                pos += 2;
                parseIdentifier(); // closing tag name
                skipWhitespaceAndNoise();
                if (!eof() && src[pos] == '>')
                    ++pos;
                break;
            }
            if (!eof() && src[pos] == '<') {
                auto child = parseElement();
                if (child) {
                    elem->children.push_back(std::move(child));
                }
                else {
                    break;
                }
            }
            else {
                // Skip inner text content if any
                ++pos;
            }
        }

        return elem;
    }
};

#endif
