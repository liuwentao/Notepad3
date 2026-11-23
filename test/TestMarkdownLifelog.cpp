#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "../lexilla/include/SciLexer.h"

using DocPos = ptrdiff_t;
using DocLn = ptrdiff_t;
constexpr int INDIC_NP3_MARKDOWN_TIME = 17;
static std::string document;
static std::vector<DocPos> lines;
static std::vector<std::pair<DocPos, DocPos>> marked;
static std::vector<std::pair<DocPos, DocPos>> cleared;
static std::vector<int> styles;
static int lexer = SCLEX_MARKDOWN;
static DocLn currentLine = 0;

static void SetDocument(const std::string& text)
{
    document = text;
    lines = {0};
    for (size_t pos = 0; pos < text.size(); ++pos) {
        if (text[pos] == '\r') {
            if (pos + 1 < text.size() && text[pos + 1] == '\n') {
                ++pos;
            }
            lines.push_back(static_cast<DocPos>(pos + 1));
        } else if (text[pos] == '\n') {
            lines.push_back(static_cast<DocPos>(pos + 1));
        }
    }
    marked.clear();
    cleared.clear();
    styles.assign(text.size(), SCE_MARKDOWN_DEFAULT);
    lexer = SCLEX_MARKDOWN;
    currentLine = 0;
}

static int SciCall_GetLexer() { return lexer; }
static DocLn SciCall_GetLineCount() { return static_cast<DocLn>(lines.size()); }
static DocPos SciCall_GetTextLength() { return static_cast<DocPos>(document.size()); }
static DocPos SciCall_PositionFromLine(DocLn line) { return lines.at(line); }
static DocPos SciCall_GetLineEndPosition(DocLn line)
{
    DocPos end = line + 1 < SciCall_GetLineCount() ? lines[line + 1] : SciCall_GetTextLength();
    while (end > lines[line] && (document[end - 1] == '\r' || document[end - 1] == '\n')) {
        --end;
    }
    return end;
}
static DocLn SciCall_LineFromPosition(DocPos pos)
{
    DocLn line = 0;
    while (line + 1 < SciCall_GetLineCount() && lines[line + 1] <= pos) {
        ++line;
    }
    return line;
}
static const char* SciCall_GetRangePointer(DocPos start, DocPos length)
{
    assert(start >= 0 && length >= 0 && start + length <= SciCall_GetTextLength());
    return document.data() + start;
}
static DocLn Sci_GetCurrentLineNumber() { return currentLine; }
static void swapos(DocPos* left, DocPos* right) { std::swap(*left, *right); }
static void SciCall_SetIndicatorCurrent(int indicator) { assert(indicator == INDIC_NP3_MARKDOWN_TIME); }
static void SciCall_IndicatorClearRange(DocPos start, DocPos length)
{
    cleared.emplace_back(start, length);
    marked.clear();
}
static void SciCall_IndicatorFillRange(DocPos start, DocPos length) { marked.emplace_back(start, length); }
static void SciCall_Colourise(DocPos, DocPos) {} // Lexer integration requires a Windows visual check.
static int SciCall_GetStyleIndexAt(DocPos pos) { return styles.at(pos); }

#include "MarkdownLifelog.inc"

int main(int argc, char** argv)
{
    for (const char* eol : {"\n", "\r\n", "\r"}) {
        for (const char* scalar : {"lifelog", "'lifelog'", "\"lifelog\"", "lifelog # journal"}) {
            SetDocument(std::string("---") + eol + "title: \"2026年\"" + eol + "type: " + scalar +
                        eol + "weight: 2026" + eol + "---" + eol + "- 09:38 解决问题");
            assert(EditIsLifelog());
        }
    }
    for (const char* text : {"", "type: lifelog\n", "---\ntype: lifelog\n",
                            "---\ntype: note\n---\ntype: lifelog\n",
                            "---\n  type: lifelog\n---", "---\ntype: lifelogger\n---",
                            "---\ntype: [lifelog]\n---", "---\ntype:lifelog\n---",
                            "---\ntype: 'lifelog\n---", "---\ntype: lifelog#bad\n---"}) {
        SetDocument(text);
        assert(!EditIsLifelog());
    }
    SetDocument("--- \ntype:\t'lifelog' # journal\n...\nbody");
    assert(EditIsLifelog());
    lexer = SCLEX_NULL;
    assert(!EditIsLifelog());

    for (const char* text : {"- 00:00 start", "- 23:59", "+ 09:38 中文", "* 12:30\tentry"}) {
        assert(_MarkdownTimeOffset(text, std::strlen(text)) == 2);
    }
    const char* nested = "  -\t09:38 中文";
    assert(_MarkdownTimeOffset(nested, std::strlen(nested)) == 4);
    for (const char* text : {"", "- ", "- 09:3", "09:38 entry", "text - 09:38 entry",
                            "- 24:00 entry", "- 12:60 entry", "- 9:38 entry", "- 09:38:00",
                            "- 09:380", "- 09:38entry", "-09:38 entry", "1. 09:38 entry"}) {
        assert(_MarkdownTimeOffset(text, std::strlen(text)) == -1);
    }

    SetDocument("- 09:38 解决问题\n- 23:59 last\n- 24:00 invalid\n");
    _UpdateMarkdownTimes(0, -1, false);
    assert(marked.size() == 2);
    assert(marked[0] == std::make_pair(DocPos{2}, DocPos{5}));
    assert(marked[1] == std::make_pair(lines[1] + 2, DocPos{5}));
    _UpdateMarkdownTimes(0, -1, true);
    assert(marked.empty());
    assert(cleared.back() == std::make_pair(DocPos{0}, SciCall_GetTextLength()));
    currentLine = 1;
    _UpdateMarkdownTimes(-1, -1, false);
    assert(marked.size() == 1 && marked[0].first == lines[1] + 2);
    _UpdateMarkdownTimes(SciCall_GetTextLength(), 0, false);
    assert(marked.size() == 2);
    lexer = SCLEX_NULL;
    _UpdateMarkdownTimes(0, -1, false);
    assert(marked.empty());

    SetDocument("");
    _UpdateMarkdownTimes(0, -1, false);
    assert(marked.empty());
    SetDocument("- 09:38 entry");
    _UpdateMarkdownTimes(3, 6, false);
    assert(marked.empty()); // Never mark beyond the requested range.

    for (int style : {SCE_MARKDOWN_CODE, SCE_MARKDOWN_CODE2, SCE_MARKDOWN_CODEBK,
                      SCE_MARKDOWN_FRONT, SCE_MARKDOWN_FRONT_KEY, SCE_MARKDOWN_FRONT_MARK}) {
        SetDocument("- 09:38 not prose");
        styles[2] = style;
        _UpdateMarkdownTimes(0, -1, false);
        assert(marked.empty());
    }
    // An edit that makes a formerly valid timestamp invalid clears its marker.
    SetDocument("- 09:38 entry");
    _UpdateMarkdownTimes(0, -1, false);
    assert(marked.size() == 1);
    document[2] = '9';
    _UpdateMarkdownTimes(0, -1, false);
    assert(marked.empty());
    std::puts("Markdown lifelog parsing and indicator regression cases passed.");

    if (argc == 3) {
        std::ifstream sample(argv[1], std::ios::binary);
        assert(sample.is_open());
        SetDocument(std::string(std::istreambuf_iterator<char>(sample), {}));
        assert(EditIsLifelog());
        _UpdateMarkdownTimes(0, -1, false);
        assert(marked.size() == static_cast<size_t>(std::strtoul(argv[2], nullptr, 10)));
        std::printf("Reference file: lifelog header and %zu timestamp candidates verified (lexer stubbed).\n", marked.size());
    }
}
