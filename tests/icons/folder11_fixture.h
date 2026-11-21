// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Original test geometry, unrelated to Folder11's artwork.
inline constexpr char kSyntheticFolder[] = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32">
  <rect x="4" y="6" width="24" height="20" rx="2" fill="#273852"/>
  <path d="M7 10h18v12H7z" fill="#ffaf69"/>
</svg>)svg";

// Original synthetic art using the extended (internal-reference) subset. Not derived from Folder11.
#define F11_SVG(body) "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 32 32\">" body "</svg>"
inline constexpr char kSynthFilterOffset[] = F11_SVG(
    "<defs><filter id=\"f\" x=\"0\" y=\"0\" width=\"32\" height=\"32\" filterUnits=\"userSpaceOnUse\" color-interpolation-filters=\"sRGB\">"
    "<feOffset dx=\"6\" dy=\"6\"/></filter></defs>"
    "<rect x=\"2\" y=\"2\" width=\"12\" height=\"12\" fill=\"#d00000\" filter=\"url(#f)\"/>");
inline constexpr char kSynthFilterBlur[] = F11_SVG(
    "<defs><filter id=\"f\" x=\"-1\" y=\"-1\" width=\"3\" height=\"3\"><feGaussianBlur stdDeviation=\"3\"/></filter></defs>"
    "<rect x=\"10\" y=\"10\" width=\"12\" height=\"12\" fill=\"#d00000\" filter=\"url(#f)\"/>");
// Inner-shadow recipe like design tools emit: flood/blend/colormatrix/offset/composite(arithmetic)/merge.
inline constexpr char kSynthFilterChain[] = F11_SVG(
    "<defs><filter id=\"f\" x=\"0\" y=\"0\" width=\"32\" height=\"32\" filterUnits=\"userSpaceOnUse\" color-interpolation-filters=\"sRGB\">"
    "<feFlood flood-opacity=\"0\" result=\"bg\"/><feBlend mode=\"normal\" in=\"SourceGraphic\" in2=\"bg\" result=\"shape\"/>"
    "<feColorMatrix in=\"SourceAlpha\" type=\"matrix\" values=\"0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 127 0\" result=\"hard\"/>"
    "<feOffset dy=\"2\"/><feComposite in2=\"hard\" operator=\"arithmetic\" k2=\"-1\" k3=\"1\"/>"
    "<feColorMatrix type=\"matrix\" values=\"0 0 0 0 1 0 0 0 0 1 0 0 0 0 1 0 0 0 0.25 0\"/>"
    "<feBlend mode=\"normal\" in2=\"shape\" result=\"inner\"/>"
    "<feFlood flood-color=\"#000000\" flood-opacity=\"0.2\" result=\"fl\"/><feComposite in=\"fl\" in2=\"hard\" operator=\"in\" result=\"c\"/>"
    "<feMerge><feMergeNode in=\"c\"/><feMergeNode in=\"inner\"/></feMerge></filter></defs>"
    "<rect x=\"6\" y=\"6\" width=\"20\" height=\"20\" rx=\"3\" fill=\"#e0a020\" filter=\"url(#f)\"/>");
inline constexpr char kSynthMask[] = F11_SVG(
    "<defs><linearGradient id=\"g\" x1=\"0\" y1=\"0\" x2=\"32\" y2=\"0\" gradientUnits=\"userSpaceOnUse\">"
    "<stop stop-color=\"#ffffff\"/><stop offset=\"1\" stop-color=\"#ffffff\"/></linearGradient></defs>"
    "<mask id=\"m\" maskUnits=\"userSpaceOnUse\" x=\"0\" y=\"0\" width=\"32\" height=\"32\"><rect width=\"16\" height=\"32\" fill=\"url(#g)\"/></mask>"
    "<g mask=\"url(#m)\"><rect width=\"32\" height=\"32\" fill=\"#d00000\"/></g>");
inline constexpr char kSynthMaskAlphaMultiply[] = F11_SVG(
    "<mask id=\"m\" style=\"mask-type:alpha\" maskUnits=\"userSpaceOnUse\" x=\"0\" y=\"0\" width=\"32\" height=\"32\">"
    "<rect width=\"16\" height=\"32\" fill=\"#ffffff\"/></mask>"
    "<g mask=\"url(#m)\"><rect width=\"32\" height=\"32\" fill=\"#d00000\"/>"
    "<g style=\"mix-blend-mode:multiply\"><rect y=\"28\" width=\"32\" height=\"4\" fill=\"#000000\" fill-opacity=\"0.2\"/></g></g>");
inline constexpr char kSynthRedundantClip[] = F11_SVG(
    "<defs><clipPath id=\"c\"><rect x=\"0\" y=\"0\" width=\"32\" height=\"32\" rx=\"0\"/></clipPath></defs>"
    "<g clip-path=\"url(#c)\"><rect x=\"4\" y=\"4\" width=\"24\" height=\"24\" fill=\"#d00000\"/></g>");
inline constexpr char kSynthEffectiveClip[] = F11_SVG(
    "<defs><clipPath id=\"c\"><circle cx=\"16\" cy=\"16\" r=\"8\"/></clipPath></defs>"
    "<rect width=\"32\" height=\"32\" fill=\"#d00000\" clip-path=\"url(#c)\"/>");
