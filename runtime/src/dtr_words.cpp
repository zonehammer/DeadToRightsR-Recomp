// Dead to Rights: Retribution's own messages: neutral wording, and Start by the name it has on the
// controller or keyboard in use.
//
// The game's texts are string tables inside its packages, one set for each language.
// sub_82779D08 readies one after it was unpacked: +32 its entries, +36 how many; an entry (24
// bytes) has the text at +4 (UTF-16), its length at +8 and the hash of its name at +16. There the
// wording for a console is exchanged, in memory only: the files on the disc stay as they are.
// The game writes U+200B after punctuation (a line may break there); it is left out of the texts
// compared here and put back into the ones that are changed.
// DTR_NO_TEXT_PATCH=1: the game's own texts.
#include "game.h"
#if GAME_DTR
#include "dtr_words.h"
#include "log.h"
#include "memory.h"

#include "ppc_context.h"

#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

extern "C" void __imp__sub_82779D08(PPCContext& ctx, uint8_t* base);

namespace
{
    struct Change { const char16_t* from; const char16_t* to; };
    // In the order they are tried: a longer text before one it contains.
    constexpr Change kChanges[] = {
        // English
        { u"turn off your console or remove your storage device", u"close the game" },
        { u"turn off your console", u"close the game" },
        { u" Please use the Xbox Dashboard to delete the damaged save file.", u" Please delete the damaged save file." },
        { u"You have not selected a storage device.  You will need to select a storage device in order to save game progress.  Do you want to select one now?",
          u"The game can't save yet.  Do you want to try again?" },
        { u"Your selected storage device has either been changed or is no longer available.  You will need to select a storage device to be able to save your game.",
          u"The save folder can't be used at the moment.  The game can't save until it is available again." },
        { u"Storage Device", u"Save Folder" },
        { u"an Xbox LIVE enabled gamer profile", u"an online profile" },
        { u"the Xbox LIVE Marketplace", u"the online store" }, { u"Xbox LIVE Marketplace", u"Online Store" },
        { u"the Xbox LIVE Leaderboards", u"the leaderboards" },
        { u"play on Xbox LIVE", u"play online" }, { u"connected to Xbox LIVE", u"online" },
        { u"your connection to Xbox LIVE", u"your connection" }, { u"an Xbox LIVE Gold Membership", u"a membership" },
        { u"Xbox LIVE Vision Camera", u"Camera" },
        { u"gamer profile", u"player profile" }, { u"Gamer Profile", u"Player Profile" },
        { u"Gamer Card", u"Player Card" }, { u"Submit Gamer Review", u"Submit Review" },
        // French
        { u"N'\u00e9teignez pas votre console, et ne retirez pas votre p\u00e9riph\u00e9rique de stockage quand", u"Ne fermez pas le jeu quand" },
        { u"N'\u00e9teignez pas votre console", u"Ne fermez pas le jeu" },
        { u" Acc\u00e9dez \u00e0 l'Interface Xbox pour supprimer le fichier endommag\u00e9.", u" Veuillez supprimer le fichier endommag\u00e9." },
        { u"Aucun p\u00e9riph\u00e9rique de stockage s\u00e9lectionn\u00e9. Un p\u00e9riph\u00e9rique de stockage est n\u00e9cessaire pour sauvegarder la progression. Voulez-vous en s\u00e9lectionner un ?",
          u"Le jeu ne peut pas encore sauvegarder. Voulez-vous r\u00e9" u"essayer ?" },
        { u"Le p\u00e9riph\u00e9rique de stockage s\u00e9lectionn\u00e9 a \u00e9t\u00e9 chang\u00e9 ou n'est plus disponible. S\u00e9lectionnez un p\u00e9riph\u00e9rique de stockage pour sauvegarder la partie.",
          u"Le dossier de sauvegarde n'est pas disponible. Le jeu ne peut pas sauvegarder pour le moment." },
        { u"P\u00e9riph\u00e9rique de stockage", u"Dossier de sauvegarde" },
        { u"un profil du joueur Xbox LIVE", u"un profil en ligne" }, { u"au March\u00e9 Xbox LIVE", u"\u00e0 la boutique en ligne" },
        { u"le March\u00e9 Xbox LIVE", u"la boutique en ligne" }, { u"March\u00e9 Xbox LIVE", u"Boutique en ligne" },
        { u"aux classements Xbox LIVE", u"aux classements" }, { u"jouer sur Xbox LIVE", u"jouer en ligne" },
        { u"connect\u00e9 \u00e0 Xbox LIVE", u"connect\u00e9" }, { u"votre connexion \u00e0 Xbox LIVE", u"votre connexion" },
        { u"Seule la console de l'h\u00f4te", u"Seul l'h\u00f4te" },
        // Italian
        { u"Non spegnere la console o rimuovere la periferica di memorizzazione quando", u"Non chiudere il gioco quando" },
        { u"Non spegnere la console", u"Non chiudere il gioco" },
        { u" Usa la Xbox Dashboard per cancellare il file di salvataggio danneggiato.", u" Cancella il file di salvataggio danneggiato." },
        { u"Non hai selezionato alcuna periferica di memorizzazione. Devi selezionarne una per poter salvare i progressi di gioco. Vuoi selezionarne una ora?",
          u"Il gioco non pu\u00f2 ancora salvare. Vuoi riprovare?" },
        { u"La periferica di memorizzazione selezionata \u00e8 stata cambiata o non \u00e8 pi\u00f9 disponibile. Seleziona una periferica di memorizzazione per salvare la partita.",
          u"La cartella di salvataggio non \u00e8 disponibile. Al momento il gioco non pu\u00f2 salvare." },
        { u"Periferica di memorizzazione", u"Cartella di salvataggio" },
        { u"un profilo giocatore abilitato per Xbox LIVE", u"un profilo online" },
        { u"al Marketplace Xbox LIVE", u"al negozio online" }, { u"il Marketplace Xbox LIVE", u"il negozio online" }, { u"Marketplace Xbox LIVE", u"Negozio online" },
        { u"alle classifiche Xbox LIVE", u"alle classifiche" }, { u"connetterti a Xbox LIVE", u"essere online" }, { u"connessione a Xbox LIVE", u"connessione" },
        // Spanish
        { u"no apagues la consola ni desconectes el dispositivo de almacenamiento", u"no cierres el juego" },
        { u"No apagues tu consola", u"No cierres el juego" },
        { u" Usa la Interfaz Xbox para borrar el archivo guardado da\u00f1" u"ado.", u" Borra el archivo guardado da\u00f1" u"ado." },
        { u"No has seleccionado un dispositivo de almacenamiento. Tienes que seleccionar un dispositivo de almacenamiento para guardar los progresos del juego. \u00bf" u"Deseas seleccionar uno ahora?",
          u"El juego a\u00fan no puede guardar. \u00bfQuieres intentarlo de nuevo?" },
        { u"El dispositivo de almacenamiento elegido ha cambiado o ya no est\u00e1 disponible. Tendr\u00e1s que elegir otro dispositivo de almacenamiento para poder guardar la partida.",
          u"La carpeta de guardado no est\u00e1 disponible. Por ahora el juego no puede guardar." },
        { u"Dispositivo de almacenamiento", u"Carpeta de guardado" },
        { u"al Bazar Xbox LIVE", u"a la tienda online" }, { u"el Bazar Xbox LIVE", u"la tienda online" }, { u"Bazar Xbox LIVE", u"Tienda online" },
        { u"los marcadores de Xbox LIVE", u"los marcadores" }, { u"conectado a Xbox LIVE", u"conectado" }, { u"la conexi\u00f3n con Xbox LIVE", u"la conexi\u00f3n" },
        // What is left, in all of them
        { u"Gamertag", u"Name" }, { u"Xbox LIVE", u"Online" },
    };
    const bool s_off = std::getenv("DTR_NO_TEXT_PATCH") != nullptr;
    // "Press START" and "PRESS START", in every language.
    constexpr uint32_t kPressStart[] = { 0xF1996561, 0xFA8324AD };

    std::u16string Load(uint8_t* base, uint32_t at, uint32_t n)
    {
        std::u16string s;
        for (uint32_t i = 0; i < n; i++)
            if (const char16_t c = char16_t(PPC_LOAD_U16(at + i * 2)); c != 0x200B)
                s += c;
        return s;
    }
    std::u16string Breaks(const std::u16string& s)
    {
        std::u16string out;
        for (char16_t c : s)
        {
            out += c;
            if (c == '.' || c == ',' || c == '!' || c == '?')
                out += char16_t(0x200B);
        }
        return out;
    }

    // In its place where it fits, else in memory of our own: made once for each text.
    std::map<std::u16string, uint32_t> s_kept;
    void Store(uint8_t* base, uint32_t entry, const std::u16string& text)
    {
        uint32_t& at = s_kept[text];
        if (!at)
        {
            at = dtr::SystemAlloc(uint32_t(text.size() + 1) * 2);
            if (!at)
                return;
            for (size_t i = 0; i <= text.size(); i++)
                PPC_STORE_U16(at + uint32_t(i) * 2, i < text.size() ? text[i] : 0);
        }
        PPC_STORE_U32(entry + 4, at);
        PPC_STORE_U32(entry + 8, uint32_t(text.size()));
    }

    // The texts that name Start. A table can be thrown away: an entry is only written to while
    // it still is the one it was.
    struct Named { uint32_t entry, hash, now; std::u16string own; };
    std::vector<Named> s_named;
    std::mutex s_lock;
    std::string s_start = "START";

    void Name(uint8_t* base, Named& n)
    {
        if (PPC_LOAD_U32(n.entry + 16) != n.hash || PPC_LOAD_U32(n.entry + 4) != n.now)
            return;
        std::u16string text = n.own;
        if (const size_t at = text.find(u"START"); at != std::u16string::npos)
            text.replace(at, 5, std::u16string(s_start.begin(), s_start.end()));
        Store(base, n.entry, text);
        n.now = PPC_LOAD_U32(n.entry + 4);
    }
}

namespace dtr::words
{
    void SetStart(uint8_t* base, const std::string& name)
    {
        std::lock_guard lock(s_lock);
        if (s_off || name.empty() || name == s_start)
            return;
        s_start = name;
        for (auto& n : s_named)
            Name(base, n);
    }
}

PPC_FUNC(sub_82779D08)
{
    __imp__sub_82779D08(ctx, base);
    const uint32_t table = ctx.r3.u32;
    if (s_off || !table)
        return;
    const uint32_t entries = PPC_LOAD_U32(table + 32), count = PPC_LOAD_U32(table + 36);
    if (!entries || count > 20000)
        return;
    std::lock_guard lock(s_lock);
    int changed = 0;
    for (uint32_t k = 0; k < count; k++)
    {
        const uint32_t e = entries + k * 24, at = PPC_LOAD_U32(e + 4), n = PPC_LOAD_U32(e + 8), hash = PPC_LOAD_U32(e + 16);
        if (!at || !n || n > 2000)
            continue;
        std::u16string text = Load(base, at, n);
        if (hash == kPressStart[0] || hash == kPressStart[1])
        {
            std::erase_if(s_named, [&](const Named& o) { return o.entry == e; });
            s_named.push_back({ e, hash, at, text });
            if (s_start != "START")
                Name(base, s_named.back());
            continue;
        }
        bool any = false;
        for (auto& c : kChanges)
        {
            const std::u16string_view from = c.from, to = c.to;
            for (size_t p = 0; (p = text.find(from, p)) != std::u16string::npos; p += to.size(), any = true)
                text.replace(p, from.size(), to);
        }
        if (any)
            Store(base, e, Breaks(text)), changed++;
    }
    if (changed)
        dtr::Log("Texts: neutral wording in %d of %u messages", changed, count);
}
#endif
