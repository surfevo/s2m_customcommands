# S2M CustomCommands

JSON yapılandırmalı, canlı yenilenebilir (`!ccreload` / `s2m_cc_reload`) CS2 Source2Mod özel komut, bilgi mesajı ve komut kısayolu (alias) eklentisi.

## Özellikler
- **Bilgi & Mesaj Komutları**: Renkli çok satırlı sohbet çıktısı (`chat_lines`), süreli `CenterHTML` (`center_html`), merkez uyarı (`alert`).
- **Komut Kısayolu (Alias)**: Oyuncu adına komut (`client_commands`) veya sunucu konsolu komutu (`server_commands`) yönlendirme; argüman enjeksiyonuna karşı `;`, `\r`, `\n` temizlemeli.
- **Görünürlük & Sessiz Mod**: `self`, `all`, `team`, `admins` hedefleme; `silent: true` veya `/` öneki ile sohbette komutu gizleme.
- **Filtre & Limitler**: İsteğe bağlı `permission`, oyuncu/sunucu bazlı `cooldown_player` / `cooldown_global`, `teams`, wildcard `maps` (`de_*`), `alive_only`.
- **Otomatik Komut Listesi**: `!komutlar` / `!help` oyuncunun yetkisine ve mevcut haritaya göre erişebildiği komutları listeler.

## Yapılandırma
`addons/source2mod/configs/s2m_customcommands/commands.json`

### Yer Tutucular (Placeholders)
- `{prefix}`, `{name}`, `{slot}`, `{userid}`, `{steamid}`, `{team}`, `{map}`, `{args}`, `{arg1}`, `{arg2}`, `{arg3}`

### Sohbet Renkleri
- `{default}`, `{white}`, `{red}`, `{lightred}`, `{darkred}`, `{green}`, `{lightgreen}`, `{lime}`, `{blue}`, `{lightblue}`, `{darkblue}`, `{gold}`, `{orange}`, `{yellow}`, `{purple}`, `{magenta}`, `{grey}`, `{silver}`
