// Dead to Rights Retribution's own messages: neutral wording, and the controller or keys in use.
//
// The game's texts are string tables ("key", then its text, a blank line between), one set for
// each language. sub_825C4260(table, text, bytes with the 0 at the end, flags) splits one up,
// after it was read and unpacked: there the wording for a console is exchanged. The files on the
// disc stay as they are.
// sub_825C3A90 and sub_825C3980 look a text up (by key, by row). "LS", "L3" and "START" in it
// become what the player has in hand, so they follow the button pictures (dtr_prompt_icons.h).
// DTR_NO_TEXT_PATCH=1: the game's own texts.
#include "game.h"
#if GAME_AFRO
#include "log.h"
#include "ppc_recomp_shared.h"
#include "dtr_words.h"

#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

PPC_EXTERN_FUNC(sub_8281BC78);   // alloc
PPC_EXTERN_FUNC(sub_8224E108);   // free

namespace
{
    struct Change { const char* from; const char* to; };
    // In the order they are tried: a longer text before one it contains.
    constexpr Change kChanges[] = {
        // English
        { "turn off the console", "close the game" },
        { "gamer profile", "player profile" },
        { "A storage device must be selected in order to save.<br>  Select a storage device?", "The game can't save yet.<br>  Try again?" },
        { "The target storage device is missing.", "The save folder can't be used." },
        { "Select another storage device?", "Try again?" },
        { "Select storage device", "Try again" },
        { "space on the storage device", "space on the drive" },
        { "the controls on your TV", "the controls of your screen" },
        { "Press START button", "Press START" },
        { "press left stick button", "press L3" },
        // French
        { "\xC3\xA9teindre la console", "fermer le jeu" },
        { "Un p\xC3\xA9riph\xC3\xA9rique de stockage doit \xC3\xAAtre s\xC3\xA9lectionn\xC3\xA9 pour sauvegarder. S\xC3\xA9lectionner un p\xC3\xA9riph\xC3\xA9rique de stockage ?",
          "Le jeu ne peut pas encore sauvegarder. R\xC3\xA9" "essayer ?" },
        { "Le p\xC3\xA9riph\xC3\xA9rique de stockage choisi est indisponible.", "Le dossier de sauvegarde est indisponible." },
        { "S\xC3\xA9lectionner un autre p\xC3\xA9riph\xC3\xA9rique de stockage ?", "R\xC3\xA9" "essayer ?" },
        { "S\xC3\xA9lectionner un p\xC3\xA9riph\xC3\xA9rique de stockage", "R\xC3\xA9" "essayer" },
        { "sur le p\xC3\xA9riph\xC3\xA9rique de stockage", "sur le disque" },
        { "les commandes du t\xC3\xA9l\xC3\xA9viseur", "les r\xC3\xA9glages de l'\xC3\xA9" "cran" },
        { "appuyer sur le stick analogique gauche", "appuyer sur L3" },
        { "avec le stick analogique gauche", "avec LS" },
        // Spanish
        { "No apagues la consola", "No cierres el juego" },
        { "Debes seleccionar un dispositivo de almacenamiento para guardar los progresos del juego. <br> \xC2\xBFQuieres hacerlo ahora?",
          "El juego a\xC3\xBAn no puede guardar.<br> \xC2\xBFQuieres intentarlo de nuevo?" },
        { "El dispositivo de almacenamiento seleccionado no est\xC3\xA1 disponible.", "La carpeta de guardado no est\xC3\xA1 disponible." },
        { "\xC2\xBFSeleccionar otro dispositivo de almacenamiento para guardar?", "\xC2\xBFReintentar?" },
        { "\xC2\xBFSeleccionar otro dispositivo de almacenamiento?", "\xC2\xBFReintentar?" },
        { "Seleccionar dispositivo de almacenamiento", "Reintentar" },
        { "en el dispositivo de almacenamiento", "en el disco" },
        { "los controles del televisor", "los controles de la pantalla" },
        { "Pulsa el bot\xC3\xB3n START", "Pulsa START" },
        { "pulsa el bot\xC3\xB3n de stick izquierdo", "pulsa L3" },
        { "+ JAI y", "+ LS y" },
        { "Stick izquierdo para mover", "LS para mover" },
        // Italian
        { "spegnere la console", "chiudere il gioco" },
        { "Per salvare, \xC3\xA8 necessario selezionare una periferica di memorizzazione.<br> Selezionare una periferica di memorizzazione?",
          "Il gioco non pu\xC3\xB2 ancora salvare.<br> Riprovare?" },
        { "La periferica di memorizzazione selezionata non \xC3\xA8 disponibile.", "La cartella di salvataggio non \xC3\xA8 disponibile." },
        { "Selezionare un'altra periferica di memorizzazione?", "Riprovare?" },
        { "Seleziona periferica di memorizzazione", "Riprova" },
        { "sulla periferica di memorizzazione", "sul disco" },
        { "i comandi della tua TV", "i comandi dello schermo" },
        { "Premi il pulsante START", "Premi START" },
        { "premi il pulsante levetta sinistro", "premi L3" },
    };
    const bool s_off = std::getenv("DTR_NO_TEXT_PATCH") != nullptr;

    int Replace(std::string& text, const std::string& from, const std::string& to)
    {
        int n = 0;
        for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size(), n++)
            text.replace(at, from.size(), to);
        return n;
    }

    // The game's own allocator (its operator new for arrays).
    uint32_t GuestCopy(const PPCContext& ctx, uint8_t* base, const std::string& text)
    {
        PPCContext c = ctx;
        c.r3.u64 = text.size() + 1;
        sub_8281BC78(c, base);
        if (c.r3.u32)
            std::memcpy(base + c.r3.u32, text.c_str(), text.size() + 1);
        return c.r3.u32;
    }

    std::mutex s_lock;
    std::map<std::pair<uint32_t, std::string>, uint32_t> s_shown;   // a text's address, the names in use: what is shown

    bool WordAt(const char* s, const char* p, const char* word)
    {
        const size_t n = std::strlen(word);
        const auto letter = [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || (c & 0x80); };
        return !std::strncmp(p, word, n) && (p == s || !letter(p[-1])) && !letter(p[n]);
    }

    void Found(PPCContext& ctx, uint8_t* base)
    {
        const uint32_t at = ctx.r3.u32;
        if (s_off || !at)
            return;
        const char* text = reinterpret_cast<const char*>(base + at);
        const size_t size = std::strlen(text);
        if (size > 400)
            return;
        // "START" only as the last word (there is also "TO START BODY POKER").
        const bool start = size > 5 && WordAt(text, text + size - 5, "START");
        bool stick = false;
        for (const char* p = text; (p = std::strchr(p, 'L')) != nullptr; p++)
            stick |= WordAt(text, p, "LS") || WordAt(text, p, "L3");
        if (!start && !stick)
            return;
        const dtr::prompts::Names names = dtr::prompts::NamesInUse();
        std::lock_guard lock(s_lock);
        uint32_t& shown = s_shown[{ at, names.stick + "|" + names.press + "|" + names.start }];
        if (!shown)
        {
            std::string out;
            for (const char* p = text; *p;)
            {
                const std::string* name = WordAt(text, p, "LS") ? &names.stick : WordAt(text, p, "L3") ? &names.press : nullptr;
                if (start && p == text + size - 5)
                {
                    out += names.start;
                    break;
                }
                if (name)
                    out += *name, p += 2;
                else
                    out += *p++;
            }
            shown = GuestCopy(ctx, base, out);
            if (!shown)
                shown = at;
        }
        ctx.r3.u64 = shown;
    }
}

extern "C" void __imp__sub_825C4260(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_825C4260)
{
    const uint32_t size = ctx.r5.u32;
    if (!s_off && ctx.r4.u32 && size)
    {
        const char* own = reinterpret_cast<const char*>(base + ctx.r4.u32);
        std::string text(own, strnlen(own, size));
        int n = 0;
        for (auto& c : kChanges)
            n += Replace(text, c.from, c.to);
        {
            std::lock_guard lock(s_lock);
            s_shown.clear();   // (another language: the same addresses may hold other texts)
        }
        if (n)
        {
            // Flags: 2, the table keeps this very memory, else it takes a copy; 1, it frees it.
            if (const uint32_t copy = GuestCopy(ctx, base, text))
            {
                if ((ctx.r6.u32 & 3) == 3)   // the table would have freed the text it was given
                {
                    PPCContext c = ctx;
                    c.r3.u64 = ctx.r4.u32;
                    sub_8224E108(c, base);
                }
                ctx.r4.u64 = copy;
                ctx.r5.u64 = text.size() + 1;
                dtr::Log("Texts: neutral wording in %d places", n);
            }
        }
    }
    __imp__sub_825C4260(ctx, base);
}

extern "C" void __imp__sub_825C3A90(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_825C3A90)
{
    __imp__sub_825C3A90(ctx, base);
    Found(ctx, base);
}
extern "C" void __imp__sub_825C3980(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_825C3980)
{
    __imp__sub_825C3980(ctx, base);
    Found(ctx, base);
}
#endif
