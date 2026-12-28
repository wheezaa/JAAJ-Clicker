#pragma once
#include <string_view>

#include "ui/Theme.h"

namespace pixels {
    inline ImVec4 Ink(char letter) {
        switch (letter) {
        case 'k': return theme::kDeep;
        case 'w': return theme::kText;
        case 's': return theme::kTextSecondary;
        case 't': return theme::kAccent;
        case 'd': return theme::kAccentDark;
        case 'b': return theme::kEarth;
        case 'h': return theme::kEarthLight;
        case 'r': return theme::kHeart;
        case 'q': return theme::kHeartShade;
        default:  return {};
        }
    }

    inline constexpr std::string_view kSymbol[] = {
        "..kkk...kkk.....", ".krrrk.krrrk....", "krwrrrkrrrrrk...", "krrrrrrrrrrrk...",
        "krrrrrkkrrrqk...", "krrrrrkwkrrqk...", ".krrrrkwwkqk....", "..krrrkwwwk.....",
        "...krrkwwwwk....", "....krkwwwwwk...", ".....kkwwwwwwk..", "......kwwwkkkk..",
        "......kwkwwk....", "......kk.kwwk...", ".........kwwk...", "..........kk....",
    };

    inline constexpr std::string_view kWordmark[] = {
        ".......................................................",
        "...kkk...kkk...........................................",
        "..krrrk.krrrk........kkkkkkkkkkkkkk.kkkkkkkkk.....kkkkk",
        ".krwrrrkrrrrrk.......kwwwkkwwwwwwwkkkwwwwwwwkk....kwwwk",
        ".krrrrrrrrrrrk.......kwwwkwwwwwwwwwkwwwwwwwwwk....kwwwk",
        ".krrrrrkkrrrqk.......kwwwkwwwkkkwwwkwwwkkkwwwk....kwwwk",
        ".krrrrrkwkrrqk.......kwwwkwwwkkkwwwkwwwkkkwwwk....kwwwk",
        "..krrrrkwwkqk........kwwwkwwwkkkwwwkwwwkkkwwwk....kwwwk",
        "...krrrkwwwk.........kwwwkwwwwwwwwwkwwwwwwwwwk....kwwwk",
        "....krrkwwwwk...kkkkkkwwwkwwwwwwwwwkwwwwwwwwwkkkkkkwwwk",
        ".....krkwwwwwk..kwwwkkwwwkwwwkkkwwwkwwwkkkwwwkwwwkkwwwk",
        "......kkwwwwwwk.kwwwkkwwwkwwwkkkwwwkwwwkkkwwwkwwwkkwwwk",
        ".......kwwwkkkk.kssssssssksssk.ksssksssk.kssskssssssssk",
        ".......kwkwwk...kksssssskksssk.ksssksssk.kssskksssssskk",
        ".......kk.kwwk..kkkkkkkkkkkkkk.kkkkkkkkk.kkkkkkkkkkkkkk",
        "..........kwwk...kkkkkkkkkkkkk.kkkkkkkkk.kkkkkkkkkkkkk.",
        "...........kk..........................................",
        ".......................................................",
    };

    inline constexpr std::string_view kHitReset[] = {
        "....kkkkkkkk....", "..kkwwwwwwwwkk..", ".kwwwwwkkwwwwwk.", ".kwwwwwkkwwwwwk.",
        "kwwwwwwkkwwwwwwk", "kwwwwwwkkwwwwwwk", "kwwwwwwkkwwwwwwk", "kwwwwwwkkkkkwwwk",
        "kwwwwwwkkkkkwwwk", "kwwwwwwwwwwwwwwk", "krwwwwwwwwwwwwrk", "krrwwwwwwwwwwrrk",
        ".krrrrrrrrrrrrk.", ".kkrrrrrrrrrrkk.", "...kkrrrrrrkk...", ".....kkkkkk.....",
    };

    inline constexpr std::string_view kWTap[] = {
        "kkkkkkkkkkkkkkkk", "kwwwwwwwwwwwwwwk", "kwwwwwwwwwwwwwwk", "kwkkwwwwwwwwkkwk",
        "kwkkwwwkkwwwkkwk", "kwkkwwwkkwwwkkwk", "kwkkwwkkkkwwkkwk", "kwkkwwkkkkwwkkwk",
        "kwwkkkkwwkkkkwwk", "kwwkkkkwwkkkkwwk", "kwwwkkwwwwkkwwwk", "kwwwwwwwwwwwwwwk",
        "kssssssssssssssk", "kssssssssssssssk", "kssssssssssssssk", "kkkkkkkkkkkkkkkk",
    };

    inline constexpr std::string_view kJumpReset[] = {
        ".......kk.......", "......kttk......", ".....kttttk.....", "....kttttttk....",
        "...kttttttttk...", "..kkkkttttkkkk..", ".....kttttk.....", ".....kttttk.....",
        ".....kddddk.....", ".....kddddk.....", ".....kkkkkk.....", "................",
        "kkkkkkkkkkkkkkkk", "khhhhhhhhhhhhhhk", "kbbbbbbbbbbbbbbk", "kkkkkkkkkkkkkkkk",
    };

    inline constexpr std::string_view kSpikes[] = {
        "...........kkk..", "...........krk..", "...........krk..", ".....kkk...krk..",
        ".....krk...krk..", ".....krk...krkkk", ".....krk...krkrk", ".....krk...krkrk",
        "kkk..krkkk.krkrk", "kwk..krkwk.krkrk", "kwkkkkrkwkkkrkrk", "kwkwkkrkwkwkrkrk",
        "kwkwkkrkwkwkqkqk", "kskskkqkskskqkqk", "kkkkkkkkkkkkkkkk", "................",
    };

    inline constexpr std::string_view kCheck[] = {
        ".......#", "......##", "#....##.", "##..##..", ".####...", "..##....", "........", "........",
    };

    inline constexpr std::string_view kChevronDown[] = {
        "........", "........", "##....##", ".##..##.", "..####..", "...##...", "........", "........",
    };

    inline constexpr std::string_view kChevronLeft[] = {
        "....##..", "...##...", "..##....", ".##.....", ".##.....", "..##....", "...##...", "....##..",
    };

    inline constexpr std::string_view kCross[] = {
        "........", "##....##", ".##..##.", "..####..", "...##...", "..####..", ".##..##.", "##....##",
    };

    inline constexpr std::string_view kMinus[] = {
        "........", "........", "........", "........", ".######.", ".######.", "........", "........",
    };

    inline constexpr std::string_view kPlus[] = {
        "........", "...##...", "...##...", ".######.", ".######.", "...##...", "...##...", "........",
    };

    inline constexpr std::string_view kWarning[] = {
        ".######.", "###..###", "###..###", "###..###", "########", "###..###", "########", ".######.",
    };

    inline constexpr std::string_view kDots[] = {
        "........", "........", "........", "##.##.##", "##.##.##", "........", "........", "........",
    };

    inline constexpr std::string_view kShare[] = {
        "...##...", "..####..", ".######.", "...##...", "#..##..#", "#..##..#", "#......#", "########",
    };

    inline constexpr std::string_view kServer[] = {
        "########", "#.#....#", "########", "........", "########", "#.#....#", "########", "........",
    };

    inline constexpr std::string_view kPencil[] = {
        ".....##.", "....####", "...####.", "..####..", ".####...", "####....", "###.....", "........",
    };

    inline constexpr std::string_view kTrash[] = {
        "..####..", "########", "........", ".######.", ".#.##.#.", ".#.##.#.", ".#.##.#.", ".######.",
    };

    inline constexpr std::string_view kHeart[] = {
        "........", ".##.##..", "#######.", "#######.", ".#####..", "..###...", "...#....", "........",
    };

    inline constexpr std::string_view kCursor[] = {
        "#.......", "##......", "###.....", "####....", "#####...", "######..", "##.#....", "...##...",
    };
}
