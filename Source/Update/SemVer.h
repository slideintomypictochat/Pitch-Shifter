#pragma once

#include <string>
#include <vector>
#include <cstdlib>
#include <cctype>

/** Minimal semantic-version handling for the updater (no JUCE dependency, unit tested).

    "1.2.0" is a recommended build, "1.2.0-test.7" a test build of the upcoming 1.2.0.
    Ordering follows semver: 1.1.0 < 1.2.0-test.3 < 1.2.0-test.12 < 1.2.0.
*/
namespace semver
{
    struct Version
    {
        int major = 0, minor = 0, patch = 0;
        std::vector<std::string> pre;   // pre-release identifiers, e.g. { "test", "7" }
        bool valid = false;

        bool isPrerelease() const { return ! pre.empty(); }
    };

    inline std::vector<std::string> split (const std::string& s, char sep)
    {
        std::vector<std::string> parts;
        std::string cur;
        for (char c : s)
        {
            if (c == sep) { parts.push_back (cur); cur.clear(); }
            else          cur += c;
        }
        parts.push_back (cur);
        return parts;
    }

    inline bool isNumber (const std::string& s)
    {
        if (s.empty()) return false;
        for (char c : s) if (! std::isdigit ((unsigned char) c)) return false;
        return true;
    }

    /** Accepts "1.2.3", "v1.2.3", "1.2.3-test.4" (build metadata after '+' is ignored). */
    inline Version parse (std::string s)
    {
        Version v;
        if (! s.empty() && (s[0] == 'v' || s[0] == 'V'))
            s.erase (0, 1);
        if (auto plus = s.find ('+'); plus != std::string::npos)
            s.erase (plus);

        std::string core = s, pre;
        if (auto dash = s.find ('-'); dash != std::string::npos)
        {
            core = s.substr (0, dash);
            pre = s.substr (dash + 1);
            if (pre.empty()) return v;   // "1.2.3-" is not a version
        }

        const auto nums = split (core, '.');
        if (nums.size() != 3 || ! isNumber (nums[0]) || ! isNumber (nums[1]) || ! isNumber (nums[2]))
            return v;

        v.major = std::atoi (nums[0].c_str());
        v.minor = std::atoi (nums[1].c_str());
        v.patch = std::atoi (nums[2].c_str());

        if (! pre.empty())
        {
            v.pre = split (pre, '.');
            for (auto& id : v.pre)
                if (id.empty()) return v; // invalid
        }
        v.valid = true;
        return v;
    }

    /** <0 if a < b, 0 if equal, >0 if a > b (semver precedence). */
    inline int compare (const Version& a, const Version& b)
    {
        if (a.major != b.major) return a.major < b.major ? -1 : 1;
        if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
        if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;

        if (a.pre.empty() || b.pre.empty())
            return a.pre.empty() == b.pre.empty() ? 0 : (a.pre.empty() ? 1 : -1); // release > pre-release

        for (size_t i = 0; i < a.pre.size() && i < b.pre.size(); ++i)
        {
            const auto& x = a.pre[i];
            const auto& y = b.pre[i];
            const bool xn = isNumber (x), yn = isNumber (y);
            if (xn && yn)
            {
                const long xi = std::atol (x.c_str()), yi = std::atol (y.c_str());
                if (xi != yi) return xi < yi ? -1 : 1;
            }
            else if (xn != yn)
            {
                return xn ? -1 : 1; // numeric identifiers sort before alphanumeric
            }
            else if (x != y)
            {
                return x < y ? -1 : 1;
            }
        }
        if (a.pre.size() != b.pre.size())
            return a.pre.size() < b.pre.size() ? -1 : 1;
        return 0;
    }

    struct Candidate
    {
        std::string tag;
        bool prerelease = false, draft = false;
    };

    /** Index of the newest release for a channel (-1 if none). The test channel also sees
        recommended releases, so testers always get whichever build is newest. */
    inline int chooseLatest (const std::vector<Candidate>& releases, bool includeTestBuilds)
    {
        int best = -1;
        Version bestVersion;
        for (size_t i = 0; i < releases.size(); ++i)
        {
            const auto& r = releases[i];
            if (r.draft) continue;
            const auto v = parse (r.tag);
            if (! v.valid) continue;
            const bool isTest = r.prerelease || v.isPrerelease();
            if (isTest && ! includeTestBuilds) continue;
            if (best < 0 || compare (v, bestVersion) > 0) { best = (int) i; bestVersion = v; }
        }
        return best;
    }

    /** Whether to offer `latest` to someone running `current` on the given channel. Besides
        newer versions, someone on a test build who switches to the recommended channel is
        offered the recommended release, even though it is a lower version. */
    inline bool shouldOffer (const Version& current, const Version& latest, bool testChannel)
    {
        if (! latest.valid) return false;
        if (! current.valid) return true;
        const int c = compare (latest, current);
        if (c > 0) return true;
        return ! testChannel && current.isPrerelease() && c != 0;
    }
}
