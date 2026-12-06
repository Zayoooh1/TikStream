using System.Globalization;
using System.Text;

namespace TikStream.Capture;

/// <summary>
/// Immutable, thread-safe TTS word/phrase blocklist with optional anti-bypass normalization
/// (case-insensitivity, Polish &amp; Unicode diacritic folding, NFKD compatibility unfolding,
/// zero-width/invisible character stripping, Cyrillic/Greek homoglyph mapping, leetspeak folding,
/// intra-word punctuation/spacing de-obfuscation, and repeated-character collapsing).
/// Empty by default — blocks nothing until the user adds entries.
/// </summary>
public sealed class TtsWordFilter
{
    public static readonly TtsWordFilter Empty = new(true, true, Array.Empty<string>());

    /// <summary>
    /// Curated default blocklist of terms and phrases that commonly trigger bans, mutes, or TOS violations
    /// on Twitch, TikTok LIVE, and Kick (Polish &amp; English). Users can freely add, remove, or edit entries.
    /// </summary>
    public static readonly string[] DefaultBannedWords =
    {
        // --- Racial & ethnic slurs (EN & PL) — Twitch / TikTok / Kick zero-tolerance ---
        "nigger", "niggers", "nigga", "niggas", "niggaz", "niglet", "nigg3r", "negro",
        "czarnuch", "czarnuchy", "czarnuchu", "czarnucha", "czarnuchem", "murzyn", "murzyny", "murzynie",
        "chink", "chinks", "gook", "gooks", "spic", "spics", "wetback", "beaner", "kike", "kikes",
        "kyke", "coon", "coons", "darkie", "raghead", "towelhead", "sandnigger", "paki", "pakis",
        "zipperhead", "jigaboo", "sambo", "golliwog", "redskin", "chinaman", "wop", "dago",
        "zyd", "zydzi", "zydzie", "zydow", "zydem", "zydka", "zydki", "jude",
        "ciapaty", "ciapaci", "ciapak", "ciapaki", "brudas", "brudasy",
        "cygan", "cyganie", "cygany", "cyganow",
        "ukrop", "ukropy", "banderowiec", "banderowcy", "kacap", "kacapy", "moskal", "moskale", "szwab", "szwaby",

        // --- Homophobic & transphobic slurs (EN & PL) — Twitch / TikTok / Kick zero-tolerance ---
        "fag", "fags", "faggot", "faggots", "faggit", "dyke", "dykes", "tranny", "trannies",
        "shemale", "ladyboy", "sodomite", "queer",
        "pedal", "pedale", "pedaly", "pedalek", "pedalow", "pedalem", "pederasta", "pederasty",
        "ciota", "cioty", "cioto", "ciotka", "cwel", "cwele", "cwelu", "cwelow", "cwelem", "lesba", "lesby",

        // --- Severe ableist / hate slurs (Twitch & TikTok strict TOS) ---
        "retard", "retards", "retarded", "spastic", "mongoloid", "autist",
        "downie", "uposledzony", "uposledzona", "niedorozwoj", "spierdolina",

        // --- Self-harm & suicide encouragement (EN & PL) — instant ban on all platforms ---
        "kys", "kill yourself", "kill urself", "go die", "commit suicide", "end your life",
        "hang yourself", "neck yourself", "rope yourself", "slit your wrists", "drink bleach",
        "jump off a bridge", "shoot yourself",
        "zabij sie", "zabijcie sie", "powies sie", "podetnij sobie", "podetnij zyly",
        "popelnij samobojstwo", "samobojstwo", "skocz z okna", "skocz z mostu", "skocz z dachu",
        "idz sie zabic", "wypij wybielacz", "zdychaj", "zdechnij",

        // --- Extremism, Nazism, Holocaust denial, terrorism (EN & PL) ---
        "heil hitler", "sieg heil", "adolf hitler", "hitler", "nazista", "nazisci", "nazizm",
        "swastyka", "swastika", "holokaust", "holocaust", "auschwitz", "komora gazowa",
        "do gazu", "zagazowac", "ku klux klan", "kkk", "white power", "white supremacy",
        "1488", "neonazi", "gestapo", "waffen ss", "al qaeda", "al kaida",
        "jihad", "dzihad", "terrorysta", "zamach bombowy", "allahu akbar",

        // --- CSAM, pedophilia, sexual violence & non-consensual content (EN & PL) ---
        "pedofil", "pedofilia", "pedophile", "pedophilia", "child porn", "kiddie porn",
        "lolicon", "shotacon", "groomer", "grooming",
        "gwalt", "zgwalcic", "zgwalce", "zgwalcony", "gwalciciel", "rapist", "raping",
        "zoofil", "zoophilia", "bestiality", "nekrofil", "necrophilia", "incest", "kazirodztwo",

        // --- Explicit sexual / pornographic terms (TikTok LIVE & Twitch strict moderation) ---
        "pornhub", "xvideos", "xnxx", "onlyfans", "redtube", "brazzers", "chaturbate", "stripchat",
        "hentai", "bukkake", "deepthroat", "blowjob", "handjob", "rimjob", "footjob", "cumshot",
        "creampie", "gangbang", "bdsm", "dildo", "vibrator", "masturbate", "masturbation",
        "masturbacja", "sperma", "ejakulacja", "orgazm", "orgasm", "penis", "vagina", "wagina",
        "clitoris", "lechtaczka", "cunt", "cunts", "twat", "whore", "whores", "slut", "sluts",
        "skank", "bitch", "motherfucker", "cocksucker", "dickhead",
        "ruchac", "rucham", "wyrucham", "ruchanie", "dziwka", "dziwki", "szmata", "szmaty",
        "kurwa", "kurwy", "kurwo", "skurwysyn", "skurwysyny", "skurwiel", "skurwiele",
        "chuj", "chuje", "chuju", "chuja", "kutas", "kutasy", "kutasa", "fiut", "fiuty",
        "pizda", "pizdy", "pizdo", "cipa", "cipka", "cipki",
        "jebac", "jebany", "jebana", "jebane", "wyjebac", "zajebie", "rozjebie",
        "pierdolic", "pierdolony", "pierdolona", "spierdalaj", "wypierdalaj", "zapierdole",

        // --- Hard drugs & illegal substances (TikTok LIVE strict ban) ---
        "kokaina", "cocaine", "heroina", "heroin", "amfetamina", "amphetamine",
        "metamfetamina", "methamphetamine", "mefedron", "fentanyl", "ecstasy", "extasy",
        "mdma", "narkotyki", "diler narkotykow",

        // --- Swatting, doxxing & violent threats ---
        "swatting", "swatted", "zswatuje", "doxx", "doxxing", "doxxed", "zdoxuje",
        "adres zamieszkania", "podloze bombe", "bomb threat",
    };

    private sealed class Rule
    {
        public required string RawClean { get; init; }
        public required string Spaced { get; init; }
        public required string Compact { get; init; }
        public required string CollapsedSpaced { get; init; }
        public required string CollapsedCompact { get; init; }
        public required bool WholeTokenOnly { get; init; }
        public required bool UseCompact { get; init; }
        public required bool UseCollapsedSpaced { get; init; }
        public required bool UseCollapsedCompact { get; init; }
        public required bool AllowLeet { get; init; }
    }

    private readonly struct InputForms
    {
        public required string Spaced { get; init; }
        public required string NoIntraPunct { get; init; }
        public required string MergedSingles { get; init; }
        public required string Compact { get; init; }
        public required string CollapsedSpaced { get; init; }
        public required string CollapsedNoIntraPunct { get; init; }
        public required string CollapsedMergedSingles { get; init; }
        public required string CollapsedCompact { get; init; }
    }

    public bool Enabled { get; }
    public bool SmartMatch { get; }
    public int Count => _rules.Length;

    private readonly Rule[] _rules;

    private TtsWordFilter(bool enabled, bool smartMatch, IEnumerable<string>? words)
    {
        Enabled = enabled;
        SmartMatch = smartMatch;
        if (words == null)
        {
            _rules = Array.Empty<Rule>();
            return;
        }

        var list = new List<Rule>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var raw in words)
        {
            if (string.IsNullOrWhiteSpace(raw)) continue;
            string clean = StripInvisible(raw).Trim();
            if (clean.Length == 0 || !seen.Add(clean)) continue;

            string canon = Canonicalize(clean);
            string spaced = BuildSpaced(canon);
            string compact = BuildCompact(canon);
            string collapsedSpaced = CollapseRepeats(spaced);
            string collapsedCompact = CollapseRepeats(compact);

            bool hasLetters = false;
            bool hasDigits = false;
            foreach (char c in compact)
            {
                if (char.IsLetter(c)) hasLetters = true;
                else if (char.IsDigit(c)) hasDigits = true;
            }

            int collapsedSpacedNonSpace = 0;
            foreach (char c in collapsedSpaced)
                if (c != ' ') collapsedSpacedNonSpace++;

            list.Add(new Rule
            {
                RawClean = clean,
                Spaced = spaced,
                Compact = compact,
                CollapsedSpaced = collapsedSpaced,
                CollapsedCompact = collapsedCompact,
                WholeTokenOnly = compact.Length <= 3 && !spaced.Contains(' '),
                UseCompact = compact.Length >= 4,
                UseCollapsedSpaced = collapsedSpacedNonSpace >= 3,
                UseCollapsedCompact = collapsedCompact.Length >= 4,
                AllowLeet = hasLetters && !hasDigits && compact.Length >= 3,
            });
        }
        _rules = list.ToArray();
    }

    public static TtsWordFilter Create(bool enabled, bool smartMatch, IEnumerable<string>? words)
        => words == null ? new TtsWordFilter(enabled, smartMatch, Array.Empty<string>()) : new TtsWordFilter(enabled, smartMatch, words);

    public bool IsBlocked(string? text)
    {
        if (!Enabled || _rules.Length == 0 || string.IsNullOrWhiteSpace(text))
            return false;

        string rawClean = StripInvisible(text);
        if (rawClean.Length == 0) return false;

        if (!SmartMatch)
        {
            foreach (var r in _rules)
            {
                if (rawClean.Contains(r.RawClean, StringComparison.OrdinalIgnoreCase))
                    return true;
            }
            return false;
        }

        string canon = Canonicalize(rawClean);
        var baseForms = BuildForms(canon);

        bool needLeet = false;
        foreach (var r in _rules)
        {
            if (MatchesRawOrForms(r, rawClean, in baseForms))
                return true;
            if (r.AllowLeet) needLeet = true;
        }

        if (!needLeet) return false;

        string leetI = FoldLeet(canon, 'i');
        if (!string.Equals(leetI, canon, StringComparison.Ordinal))
        {
            var leetIForms = BuildForms(leetI);
            foreach (var r in _rules)
            {
                if (r.AllowLeet && MatchesForms(r, in leetIForms))
                    return true;
            }
        }

        if (canon.Contains('1') || canon.Contains('|'))
        {
            string leetL = FoldLeet(canon, 'l');
            if (!string.Equals(leetL, canon, StringComparison.Ordinal) && !string.Equals(leetL, leetI, StringComparison.Ordinal))
            {
                var leetLForms = BuildForms(leetL);
                foreach (var r in _rules)
                {
                    if (r.AllowLeet && MatchesForms(r, in leetLForms))
                        return true;
                }
            }
        }

        return false;
    }

    public bool IsAnyBlocked(IEnumerable<string?>? texts)
    {
        if (!Enabled || _rules.Length == 0 || texts == null)
            return false;
        foreach (var t in texts)
        {
            if (IsBlocked(t)) return true;
        }
        return false;
    }

    private static bool ContainsWholeToken(string haystack, string needle)
    {
        if (needle.Length == 0 || haystack.Length < needle.Length) return false;
        int idx = 0;
        while ((idx = haystack.IndexOf(needle, idx, StringComparison.Ordinal)) >= 0)
        {
            bool leftOk = idx == 0 || haystack[idx - 1] == ' ';
            int end = idx + needle.Length;
            bool rightOk = end == haystack.Length || haystack[end] == ' ';
            if (leftOk && rightOk) return true;
            idx++;
        }
        return false;
    }

    private static bool MatchesRawOrForms(Rule r, string rawClean, in InputForms f)
    {
        if (!r.WholeTokenOnly && rawClean.Contains(r.RawClean, StringComparison.OrdinalIgnoreCase))
            return true;
        if (r.Spaced.Length == 0)
            return false;
        return MatchesForms(r, in f);
    }

    private static bool MatchesForms(Rule r, in InputForms f)
    {
        if (r.Spaced.Length > 0)
        {
            if (r.WholeTokenOnly)
            {
                if (ContainsWholeToken(f.Spaced, r.Spaced)) return true;
                if (ContainsWholeToken(f.NoIntraPunct, r.Spaced)) return true;
                if (ContainsWholeToken(f.MergedSingles, r.Spaced)) return true;
            }
            else
            {
                if (f.Spaced.Contains(r.Spaced, StringComparison.Ordinal)) return true;
                if (f.NoIntraPunct.Contains(r.Spaced, StringComparison.Ordinal)) return true;
                if (f.MergedSingles.Contains(r.Spaced, StringComparison.Ordinal)) return true;
            }
        }
        if (r.UseCompact && r.Compact.Length > 0 && f.Compact.Contains(r.Compact, StringComparison.Ordinal))
            return true;

        if (r.UseCollapsedSpaced && r.CollapsedSpaced.Length > 0)
        {
            if (r.WholeTokenOnly)
            {
                if (ContainsWholeToken(f.CollapsedSpaced, r.CollapsedSpaced)) return true;
                if (ContainsWholeToken(f.CollapsedNoIntraPunct, r.CollapsedSpaced)) return true;
                if (ContainsWholeToken(f.CollapsedMergedSingles, r.CollapsedSpaced)) return true;
            }
            else
            {
                if (f.CollapsedSpaced.Contains(r.CollapsedSpaced, StringComparison.Ordinal)) return true;
                if (f.CollapsedNoIntraPunct.Contains(r.CollapsedSpaced, StringComparison.Ordinal)) return true;
                if (f.CollapsedMergedSingles.Contains(r.CollapsedSpaced, StringComparison.Ordinal)) return true;
            }
        }
        if (r.UseCollapsedCompact && r.CollapsedCompact.Length > 0 && f.CollapsedCompact.Contains(r.CollapsedCompact, StringComparison.Ordinal))
            return true;

        return false;
    }

    private static InputForms BuildForms(string canon)
    {
        string spaced = BuildSpaced(canon);
        string noIntra = BuildNoIntraPunct(canon);
        string merged = MergeSingleCharTokens(spaced);
        string compact = BuildCompact(canon);
        return new InputForms
        {
            Spaced = spaced,
            NoIntraPunct = noIntra,
            MergedSingles = merged,
            Compact = compact,
            CollapsedSpaced = CollapseRepeats(spaced),
            CollapsedNoIntraPunct = CollapseRepeats(noIntra),
            CollapsedMergedSingles = CollapseRepeats(merged),
            CollapsedCompact = CollapseRepeats(compact),
        };
    }

    private static string StripInvisible(string s)
    {
        var sb = new StringBuilder(s.Length);
        foreach (char c in s)
        {
            var cat = CharUnicodeInfo.GetUnicodeCategory(c);
            if (cat == UnicodeCategory.Format) continue;
            if (cat == UnicodeCategory.Control && c != '\t' && c != '\r' && c != '\n') continue;
            sb.Append(c);
        }
        return sb.ToString();
    }

    private static string Canonicalize(string s)
    {
        string decomposed;
        try { decomposed = s.Normalize(NormalizationForm.FormKD); }
        catch { decomposed = s; }

        var sb = new StringBuilder(decomposed.Length);
        foreach (char raw in decomposed)
        {
            var cat = CharUnicodeInfo.GetUnicodeCategory(raw);
            if (cat is UnicodeCategory.NonSpacingMark or UnicodeCategory.SpacingCombiningMark or UnicodeCategory.EnclosingMark or UnicodeCategory.Format)
                continue;
            if (cat == UnicodeCategory.Control)
            {
                if (raw is '\r' or '\n' or '\t') sb.Append(' ');
                continue;
            }
            if (char.IsWhiteSpace(raw))
            {
                sb.Append(' ');
                continue;
            }

            char c = char.ToLowerInvariant(raw);
            switch (c)
            {
                // Latin characters that do not decompose in NFKD
                case 'ł': sb.Append('l'); break;
                case 'đ': sb.Append('d'); break;
                case 'ø': sb.Append('o'); break;
                case 'ı': sb.Append('i'); break;
                case 'ß': sb.Append("ss"); break;
                case 'æ': sb.Append("ae"); break;
                case 'œ': sb.Append("oe"); break;

                // Common Cyrillic homoglyphs
                case 'а': sb.Append('a'); break;
                case 'в': sb.Append('b'); break;
                case 'е': sb.Append('e'); break;
                case 'ё': sb.Append('e'); break;
                case 'і': sb.Append('i'); break;
                case 'ї': sb.Append('i'); break;
                case 'ј': sb.Append('j'); break;
                case 'к': sb.Append('k'); break;
                case 'м': sb.Append('m'); break;
                case 'н': sb.Append('h'); break;
                case 'о': sb.Append('o'); break;
                case 'р': sb.Append('p'); break;
                case 'с': sb.Append('c'); break;
                case 'ѕ': sb.Append('s'); break;
                case 'т': sb.Append('t'); break;
                case 'у': sb.Append('y'); break;
                case 'х': sb.Append('x'); break;

                // Common Greek homoglyphs
                case 'α': sb.Append('a'); break;
                case 'β': sb.Append('b'); break;
                case 'ε': sb.Append('e'); break;
                case 'η': sb.Append('n'); break;
                case 'ι': sb.Append('i'); break;
                case 'κ': sb.Append('k'); break;
                case 'μ': sb.Append('m'); break;
                case 'ν': sb.Append('v'); break;
                case 'ο': sb.Append('o'); break;
                case 'ρ': sb.Append('p'); break;
                case 'τ': sb.Append('t'); break;
                case 'υ': sb.Append('u'); break;
                case 'χ': sb.Append('x'); break;

                default: sb.Append(c); break;
            }
        }
        return sb.ToString();
    }

    private static string FoldLeet(string canon, char oneAs)
    {
        var sb = new StringBuilder(canon.Length);
        for (int i = 0; i < canon.Length; i++)
        {
            char c = canon[i];
            bool prevAlnum = i > 0 && char.IsLetterOrDigit(canon[i - 1]);
            bool nextAlnum = i + 1 < canon.Length && char.IsLetterOrDigit(canon[i + 1]);
            switch (c)
            {
                case '0': sb.Append('o'); break;
                case '1': sb.Append(oneAs); break;
                case '3': sb.Append('e'); break;
                case '4': sb.Append('a'); break;
                case '5': sb.Append('s'); break;
                case '7': sb.Append('t'); break;
                case '8': sb.Append('b'); break;
                case '@': sb.Append(prevAlnum || nextAlnum ? 'a' : c); break;
                case '$': sb.Append(prevAlnum || nextAlnum ? 's' : c); break;
                case '!': sb.Append(nextAlnum ? 'i' : c); break;
                case '|': sb.Append(prevAlnum || nextAlnum ? oneAs : c); break;
                case '+': sb.Append(prevAlnum && nextAlnum ? 't' : c); break;
                default: sb.Append(c); break;
            }
        }
        return sb.ToString();
    }

    private static string BuildSpaced(string canon)
    {
        var sb = new StringBuilder(canon.Length);
        bool lastSpace = true;
        foreach (char c in canon)
        {
            if (char.IsLetterOrDigit(c))
            {
                sb.Append(c);
                lastSpace = false;
            }
            else if (!lastSpace)
            {
                sb.Append(' ');
                lastSpace = true;
            }
        }
        if (sb.Length > 0 && sb[^1] == ' ') sb.Length--;
        return sb.ToString();
    }

    private static string BuildNoIntraPunct(string canon)
    {
        var sb = new StringBuilder(canon.Length);
        bool lastSpace = true;
        foreach (char c in canon)
        {
            if (char.IsLetterOrDigit(c))
            {
                sb.Append(c);
                lastSpace = false;
            }
            else if (c == ' ')
            {
                if (!lastSpace)
                {
                    sb.Append(' ');
                    lastSpace = true;
                }
            }
            // Non-space punctuation is omitted so "z.y.d" -> "zyd" while preserving spaces between words.
        }
        if (sb.Length > 0 && sb[^1] == ' ') sb.Length--;
        return sb.ToString();
    }

    private static string BuildCompact(string canon)
    {
        var sb = new StringBuilder(canon.Length);
        foreach (char c in canon)
            if (char.IsLetterOrDigit(c)) sb.Append(c);
        return sb.ToString();
    }

    private static string MergeSingleCharTokens(string spaced)
    {
        if (spaced.Length == 0) return spaced;
        var tokens = spaced.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        if (tokens.Length <= 1) return spaced;

        var sb = new StringBuilder(spaced.Length);
        int i = 0;
        while (i < tokens.Length)
        {
            if (sb.Length > 0) sb.Append(' ');
            if (tokens[i].Length == 1)
            {
                while (i < tokens.Length && tokens[i].Length == 1)
                {
                    sb.Append(tokens[i]);
                    i++;
                }
            }
            else
            {
                sb.Append(tokens[i]);
                i++;
            }
        }
        return sb.ToString();
    }

    private static string CollapseRepeats(string s)
    {
        if (s.Length <= 1) return s;
        var sb = new StringBuilder(s.Length);
        char prev = '\0';
        foreach (char c in s)
        {
            if (c != prev || c == ' ')
            {
                sb.Append(c);
                prev = c;
            }
        }
        return sb.ToString();
    }
}
