#include "light_meter.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace
{
    void print_usage(const char* program)
    {
        std::cerr
            << "Usage:\n"
            << "  " << program << " (--lux LUX | --ev EV100) [--iso ISO] [--compensation STOPS]\n"
            << "      [--aperture F_NUMBER | --shutter SPEED] [--json]\n\n"
            << "Solve a camera exposure from illuminance in lux or a meter EV reading at ISO 100.\n"
            << "Without --shutter, solve shutter time for --aperture (default f/5.6).\n"
            << "With --shutter, solve the required aperture. SPEED accepts seconds or tokens such as 1/125s.\n"
            << "Positive compensation asks for a brighter exposure.\n";
    }

    bool parse_number(const char* text, float* value)
    {
        if (!text || !*text) return false;
        errno = 0;
        char* end = nullptr;
        const float parsed = std::strtof(text, &end);
        if (end != text && *end == '\0' && errno != ERANGE && std::isfinite(parsed))
        {
            *value = parsed;
            return true;
        }

        const float stop_value = lm_parse_stop_token(text);
        if (stop_value != 0.0f && std::isfinite(stop_value))
        {
            *value = stop_value;
            return true;
        }
        return false;
    }

    // "1/244 s" for sub-second speeds (two fixed decimals would round them to 0.00), plain seconds otherwise.
    std::string format_shutter(float seconds)
    {
        std::ostringstream out;
        if (!std::isfinite(seconds) || seconds <= 0.0f)
        {
            out << "invalid";
            return out.str();
        }
        if (seconds < 0.95f && (1.0f / seconds) <= 1e9f)
            out << "1/" << std::fixed << std::setprecision(0) << std::round(1.0f / seconds) << " s";
        else if (seconds < 0.95f)
            out << std::scientific << std::setprecision(2) << seconds << " s";
        else
            out << std::fixed << std::setprecision(seconds < 10.0f ? 1 : 0) << seconds << " s";
        return out.str();
    }

    bool option_value(int argc, char** argv, int* index, const char** value)
    {
        if (*index + 1 >= argc) return false;
        *value = argv[++(*index)];
        return true;
    }

    int fail(const char* program, const std::string& message)
    {
        std::cerr << "Error: " << message << "\n\n";
        print_usage(program);
        return 2;
    }
}

int main(int argc, char** argv)
{
    bool have_lux = false;
    bool have_ev = false;
    bool have_shutter = false;
    bool json = false;
    float lux = 0.0f;
    float ev100 = 0.0f;
    float iso = 100.0f;
    float aperture = 5.6f;
    float shutter = 0.0f;
    float compensation = 0.0f;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h")
        {
            print_usage(argv[0]);
            return 0;
        }
        if (arg == "--json")
        {
            json = true;
            continue;
        }

        const char* raw = nullptr;
        if (arg == "--lux" || arg == "--ev" || arg == "--iso" || arg == "--aperture" ||
            arg == "--shutter" || arg == "--compensation")
        {
            if (!option_value(argc, argv, &i, &raw))
                return fail(argv[0], "missing value after " + arg);
        }
        else
        {
            return fail(argv[0], "unknown option: " + arg);
        }

        float parsed = 0.0f;
        if (!parse_number(raw, &parsed))
            return fail(argv[0], "invalid numeric value for " + arg + ": " + raw);

        if (arg == "--lux")
        {
            have_lux = true;
            lux = parsed;
        }
        else if (arg == "--ev")
        {
            have_ev = true;
            ev100 = parsed;
        }
        else if (arg == "--iso") iso = parsed;
        else if (arg == "--aperture") aperture = parsed;
        else if (arg == "--shutter")
        {
            have_shutter = true;
            shutter = parsed;
        }
        else if (arg == "--compensation") compensation = parsed;
    }

    if (have_lux == have_ev)
        return fail(argv[0], "provide exactly one of --lux or --ev");
    if (!std::isfinite(iso) || iso <= 0.0f)
        return fail(argv[0], "ISO must be greater than zero");
    if (have_lux && (!std::isfinite(lux) || lux <= 0.0f))
        return fail(argv[0], "lux must be greater than zero");
    if (!have_shutter && (!std::isfinite(aperture) || aperture <= 0.0f))
        return fail(argv[0], "aperture must be greater than zero");
    if (have_shutter && (!std::isfinite(shutter) || shutter <= 0.0f))
        return fail(argv[0], "shutter time must be greater than zero");

    if (have_lux) ev100 = lm_ev100_from_lux(lux);
    const float meter_ev = lm_ev_at_iso(ev100, iso);
    const float exposure_ev = meter_ev - compensation;
    if (have_shutter)
        aperture = lm_aperture_from_ev_shutter(exposure_ev, shutter);
    else
        shutter = lm_shutter_from_ev_aperture(exposure_ev, aperture);

    if (!std::isfinite(aperture) || aperture <= 0.0f || !std::isfinite(shutter) || shutter <= 0.0f)
        return fail(argv[0], "the requested settings do not produce a finite exposure");

    if (json)
    {
        std::cout << std::fixed << std::setprecision(4)
                  << "{\"ev100\":" << ev100
                  << ",\"iso\":" << iso
                  << ",\"meter_ev_at_iso\":" << meter_ev
                  << ",\"compensation_stops\":" << compensation
                  << ",\"exposure_ev\":" << exposure_ev
                  << ",\"aperture\":" << aperture
                  << ",\"shutter_seconds\":" << shutter << "}\n";
    }
    else
    {
        std::cout << std::fixed << std::setprecision(2)
                  << "EV100: " << ev100 << "\n"
                  << "ISO: " << iso << "\n"
                  << "Meter EV at ISO: " << meter_ev << "\n"
                  << "Exposure compensation: " << compensation << " stops\n"
                  << "Exposure EV: " << exposure_ev << "\n"
                  << "Aperture: f/" << aperture << "\n"
                  << "Shutter: " << format_shutter(shutter) << " ("
                  << std::defaultfloat << std::setprecision(4) << shutter << " seconds)\n";
    }
    return 0;
}
