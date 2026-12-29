#include "light_meter.h"
#include "reciprocity.h"
#include "stop_tables.h"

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
            << "      [--aperture F_NUMBER | --shutter SPEED] [--compensation-means more|less] [--json]\n"
            << "      [--film FILM | --reciprocity-exponent P]\n"
            << "  " << program << " --list-films\n\n"
            << "Solve a camera exposure from illuminance in lux or a meter EV reading at ISO 100.\n"
            << "Without --shutter, solve shutter time for --aperture (default f/5.6).\n"
            << "With --shutter, solve the required aperture. SPEED accepts seconds or tokens such as 1/125s.\n"
            << "The nearest marked stop is shown too, with how much more (+) or less (-) light it gives.\n"
            << "Positive compensation gives more light, as on a camera; with\n"
            << "--compensation-means less it gives less light instead.\n"
            << "--film also shows the time corrected for that film's reciprocity failure, from its datasheet.\n"
            << "--reciprocity-exponent does it with your own exponent (1 to 3): above 1 s, corrected = metered^P.\n"
            << "With --shutter, SPEED is the metered time, and the corrected time goes with the solved aperture.\n";
    }

    void print_films()
    {
        int count = 0;
        const lm_film_t* films = lm_films(&count);
        for (int i = 0; i < count; ++i)
            std::cout << std::left << std::setw(11) << films[i].id << films[i].name << " - " << films[i].source << "\n";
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
        const float whole = std::round(1.0f / seconds);
        if (seconds < 0.95f && std::fabs(whole * seconds - 1.0f) > 0.05f)
            out << std::fixed << std::setprecision(2) << seconds << " s"; // 0.75 s is not close to any 1/N
        else if (seconds < 0.95f && whole <= 1e9f)
            out << "1/" << std::fixed << std::setprecision(0) << whole << " s";
        else if (seconds < 0.95f)
            out << std::scientific << std::setprecision(2) << seconds << " s";
        else
            out << std::fixed << std::setprecision(seconds < 10.0f ? 1 : 0) << seconds << " s";
        return out.str();
    }

    // format_shutter(), with minutes and seconds added where they are easier to time.
    std::string format_long_time(float seconds)
    {
        std::ostringstream out;
        out << format_shutter(seconds);
        if (seconds >= 60.0f && seconds < 1e8f)
        {
            const long total = std::lround(seconds);
            out << " = ";
            if (total >= 3600) out << total / 3600 << " h ";
            out << total / 60 % 60 << " min " << total % 60 << " s";
        }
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
    bool compensation_adds_light = true;
    float lux = 0.0f;
    float ev100 = 0.0f;
    float iso = 100.0f;
    float aperture = 5.6f;
    float shutter = 0.0f;
    float compensation = 0.0f;
    const lm_film_t* film = nullptr;
    float exponent = 0.0f; // 0: no custom exponent given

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
        if (arg == "--list-films")
        {
            print_films();
            return 0;
        }
        if (arg == "--film")
        {
            const char* id = nullptr;
            if (!option_value(argc, argv, &i, &id))
                return fail(argv[0], "missing value after " + arg);
            film = lm_find_film(id);
            if (!film)
                return fail(argv[0], std::string("unknown film: ") + id + " (see --list-films)");
            continue;
        }
        if (arg == "--compensation-means")
        {
            const char* direction = nullptr;
            if (!option_value(argc, argv, &i, &direction))
                return fail(argv[0], "missing value after " + arg);
            const std::string value = direction;
            if (value != "more" && value != "less")
                return fail(argv[0], arg + " must be more or less, not: " + value);
            compensation_adds_light = value == "more";
            continue;
        }

        const char* raw = nullptr;
        if (arg == "--lux" || arg == "--ev" || arg == "--iso" || arg == "--aperture" ||
            arg == "--shutter" || arg == "--compensation" || arg == "--reciprocity-exponent")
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
        else if (arg == "--reciprocity-exponent")
        {
            if (parsed < 1.0f || parsed > 3.0f)
                return fail(argv[0], arg + " must be from 1 to 3");
            exponent = parsed;
        }
    }

    if (have_lux == have_ev)
        return fail(argv[0], "provide exactly one of --lux or --ev");
    if (film && exponent > 0.0f)
        return fail(argv[0], "provide only one of --film or --reciprocity-exponent");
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
    const float exposure_ev = compensation_adds_light ? meter_ev - compensation : meter_ev + compensation;
    if (have_shutter)
        aperture = lm_aperture_from_ev_shutter(exposure_ev, shutter);
    else
        shutter = lm_shutter_from_ev_aperture(exposure_ev, aperture);

    if (!std::isfinite(aperture) || aperture <= 0.0f || !std::isfinite(shutter) || shutter <= 0.0f)
        return fail(argv[0], "the requested settings do not produce a finite exposure");

    // The solved setting as the nearest one marked on the panel's scales, and how much more light that lets in.
    const char* const* marks = have_shutter ? fstOptions : spdOptions;
    const int mark_count = static_cast<int>(have_shutter ? sizeof(fstOptions) / sizeof(fstOptions[0])
                                                         : sizeof(spdOptions) / sizeof(spdOptions[0]));
    const char* marked = marks[lm_nearest_option(marks, mark_count, have_shutter ? aperture : shutter, 1)];
    const float marked_value = lm_parse_stop_token(marked);
    const float marked_error = have_shutter ? 2.0f * std::log2(aperture / marked_value)
                                            : std::log2(marked_value / shutter);

    const bool correct = film || exponent > 0.0f;
    const float corrected = film ? lm_film_corrected_time(film, shutter)
                                 : lm_reciprocity_from_exponent(shutter, exponent);
    // Only a table ends; an exponent fails only by overflowing.
    const bool past_data = film && film->point_count > 0 && corrected <= 0.0f;
    if (correct && !past_data && corrected <= 0.0f)
        return fail(argv[0], "the corrected time is too long to calculate");
    const float correction_stops = correct && !past_data ? std::log2(corrected / shutter) : 0.0f;

    if (json)
    {
        std::cout << std::fixed << std::setprecision(4)
                  << "{\"ev100\":" << ev100
                  << ",\"iso\":" << iso
                  << ",\"meter_ev_at_iso\":" << meter_ev
                  << ",\"compensation_stops\":" << compensation
                  << ",\"compensation_means\":\"" << (compensation_adds_light ? "more" : "less") << "\""
                  << ",\"exposure_ev\":" << exposure_ev
                  << (have_shutter ? ",\"nearest_marked_aperture\":\"" : ",\"nearest_marked_shutter\":\"") << marked
                  << "\",\"marked_error_stops\":" << marked_error
                  << ",\"aperture\":" << aperture
                  << ",\"shutter_seconds\":" << std::defaultfloat << std::setprecision(7) << shutter;
        if (correct)
        {
            if (film) std::cout << ",\"film\":\"" << film->id << "\"";
            else std::cout << ",\"reciprocity_exponent\":" << exponent;
            // null: the metered time is past the end of the film's datasheet
            if (past_data) std::cout << ",\"corrected_shutter_seconds\":null,\"reciprocity_stops\":null";
            else std::cout << ",\"corrected_shutter_seconds\":" << corrected
                           << ",\"reciprocity_stops\":" << std::fixed << std::setprecision(4) << correction_stops;
        }
        std::cout << "}\n";
    }
    else
    {
        std::cout << std::fixed << std::setprecision(2)
                  << "EV100: " << ev100 << "\n"
                  << "ISO: " << iso << "\n"
                  << "Meter EV at ISO: " << meter_ev << "\n"
                  << "Exposure compensation: " << compensation << " stops (+ means "
                  << (compensation_adds_light ? "more" : "less") << " light)\n"
                  << "Exposure EV: " << exposure_ev << "\n"
                  << "Aperture: f/" << aperture << "\n"
                  << "Shutter: " << format_shutter(shutter) << " ("
                  << std::defaultfloat << std::setprecision(4) << shutter << " seconds)\n"
                  << (have_shutter ? "Nearest marked aperture: f/" : "Nearest marked shutter: ") << marked
                  << " (" << std::fixed << std::setprecision(2) << std::showpos << marked_error << " stops)\n"
                  << std::noshowpos;
        if (correct)
        {
            std::cout << "Reciprocity: ";
            if (film) std::cout << film->name << " (" << film->source << ")\n";
            else std::cout << "exponent " << std::defaultfloat << exponent << "\n";
            std::cout << "  Metered time:   " << format_long_time(shutter) << "\n"
                      << "  Corrected time: ";
            if (past_data)
                std::cout << "unknown (the datasheet stops at "
                          << format_shutter(film->points[film->point_count - 1].metered_s) << ")\n";
            else if (corrected == shutter)
                std::cout << format_long_time(corrected) << " (no correction needed)\n";
            else
                std::cout << format_long_time(corrected) << " (" << std::fixed << std::setprecision(2)
                          << std::showpos << correction_stops << " stops)\n";
        }
    }
    return 0;
}
