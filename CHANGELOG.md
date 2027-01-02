# Changelog

## [Unreleased]

Baseado em MeshCore v1.19.0
main@a2921870ce519bc05db29e1a8aa6d717ba19624c

### Funcionalidades

- UPSTREAM: Sincronizado com MeshCore v1.19.0 (companion/repeater/room-server). O upstream passa a descartar sempre os pacotes cujo cabeçalho LoRa indique que não têm CRC; a verificação própria do lusofw (`lastRxHasCRC`, com rejeição em caso de erro do driver) foi removida e a flag `LUSOFW_PACKET_FILTER` passa a cobrir apenas o alinhamento do texto cifrado.
- UPSTREAM: Sincronizado com MeshCore v1.18.0 (companion/repeater/room-server). Os comandos de rádio (`set/get af`, `dutycycle`, `tx`, `int.thresh`, `cad`, `rxdelay`, `txdelay`, `direct.txdelay`, `agc.reset.interval`, `multi.acks`, `radio.rxgain`, `path.hash.mode`) passam a ser tratados por `CommonRadioPrefs`; `set tx`, `set af` e `set dutycycle` continuam a bloquear o AutoRegions (`radio_manual`).

- NRF52: `start ota` reinicia sempre para o bootloader, que faz a actualização. O serviço BLE DFU do firmware foi removido, o que liberta cerca de 34 KB de flash nos repetidores. O GDFU abre o DFU por rádio; o Adafruit e o OTAFIX abrem o DFU por BLE. A resposta é `OK: 0x<target_id>`, os 32 bits inferiores do endereço BLE. **Atenção:** o nó sai da rede enquanto o bootloader espera. O OTAFIX 2.3 não tem timeout e só volta ao firmware depois de uma actualização ou de um reset, por isso não envie `start ota` a um nó remoto com OTAFIX.
- DOCS: As FAQ passam a recomendar o bootloader GDFU em vez do OTAFIX nas placas que o GDFU suporta. O T1000-E é suportado apenas com o Companion Bootloader, como proxy para actualizar outras placas. O OTAFIX continua a ser a opção para actualizar o próprio T1000-E por Bluetooth e para as placas que o GDFU não suporta.

- REPETIDOR: Adicionada uma ponte sem fios de 2,4 GHz para placas nRF52 (flag de build `WITH_NRF52_WIRELESS_BRIDGE`), portada do PR [meshcore-dev/MeshCore#3514](https://github.com/meshcore-dev/MeshCore/pull/3514). Dois repetidores próximos trocam pacotes pelo rádio interno do nRF52 e podem usar parâmetros LoRa diferentes. Nestes builds, a ponte está ligada por omissão. `set bridge.channel` aceita 1-3 (2482, 2450 e 2424 MHz) e o novo `set bridge.txpower` aceita de -20 a 8 dBm (4 por omissão). A ponte não comunica com pontes ESP-NOW. Reinicia-se quando o cristal de alta frequência (HFXO) pára, o que acontece ao desligar o cabo USB. O port inclui o commit `1b396058` do PR, que retira o endereço do CRC de hardware (anomalia 245 do nRF52840) e altera o formato no ar: as placas com uma versão anterior da ponte têm de ser actualizadas.

- ADVERTS: Com a flag de build `LUSOFW_ADVERT_VERSION` (activa por omissão), os adverts passam a incluir a versão do lusofw em 2 bytes, no campo `feature 2`. Um bit distingue as builds oficiais de todas as outras. O nome do nó nunca é encurtado. Nos repetidores cujo nome não deixa espaço, um em cada sete flood adverts agendados leva a versão e a localização em vez do nome. Os companions ignoram esse advert e mantêm o nome do contacto. As ferramentas com `meshcore.js` 1.11.0 ou anterior têm de ser actualizadas, porque mostram estes bytes no início do nome.

- CLIENTE: Os companions SenseCAP MeshTracker X1, SenseCAP Solar P1, Seeed T1000-E e Wio Tracker L1 passam a incluir GPS. O companion Heltec T1 deixa de o incluir.

- REPETIDOR: Com a flag de build `LUSOFW_PACKET_FILTER` (activa por omissão), adicionado filtro de reencaminhamento por tipo de pacote (`set filter <tipo> ...`). Para cada tipo de payload (`req`, `resp`, `txt`, `ack`, `advert`, `grp_txt`, `grp_data`, `anon_req`, `path`, `trace`, `multipart`, `control`, `raw`) é possível proibir o reencaminhamento (`deny` para tudo, `deny flood` ou `deny direct` para um só tipo de rota) e, apenas para floods, limitar o número de saltos (`hops <n>`) ou aplicar uma quota por período que permite rajadas (`rate <soft> <hard>`): os primeiros `soft` pacotes saem de imediato, entre `soft` e `hard` sai um pacote a cada `período / (hard - soft)` e, atingido `hard`, o tipo deixa de ser reencaminhado até saírem da janela os pacotes mais antigos. O período (`set filter.period`, 10-3600 s, por omissão 60 s) é uma janela deslizante, pelo que em qualquer período nunca são reencaminhados mais do que `hard` pacotes. As regras só se aplicam com `set packet.filter on` (por omissão `off`; com `off` nada é verificado nem contado e as regras são mantidas). A regra é avaliada depois de `flood.max.*`, das regiões e da detecção de loops; uma cópia já reencaminhada não gasta quota. Os pacotes directos `txt`, `ack` e `multipart` são sempre reencaminhados, para não bloquear mensagens privadas nem as respectivas confirmações. Os pacotes dirigidos ao próprio repetidor são sempre processados. Todos os tipos começam `off`. `get filter` lista as regras activas. A documentação completa, com exemplos, está em `docs/packet_filter.md`.

- REPETIDOR: `get filter.stats` mostra o que cada metade do filtro de pacotes descartou e porquê: tramas recebidas sem CRC de cabeçalho ou com texto cifrado desalinhado, pacotes que o filtro por tipo deixou passar, os descartes por regra (`deny`, `hops`, `pace`, `hard`), os descartes de `flood.max.hash1/2/3` e o descarte mais recente (tipo, motivo, saltos e há quanto tempo). `get filter <tipo>` passa a mostrar `passed` e `dropped` desse tipo. Os contadores vivem na RAM; `clear stats` repõe-nos a zero. O repetidor envia também um resumo, apenas a administradores, nos canais 64 a 71 do separador Telemetria da aplicação (descartes e passagens do filtro por tipo, percentagem de descarte, descartes do lado da recepção, por regra e dos limites por tamanho de hash).

- REPETIDOR: Com a mesma flag, adicionado `set flood.max.hash1|hash2|hash3 <n>`, que limita os saltos dos pacotes flood pelo tamanho dos hashes do seu caminho (1, 2 ou 3 bytes), independentemente do tipo. As predefinições são o máximo de saltos que um caminho de 64 bytes comporta (`64`, `32`, `21`), ou seja, sem limite adicional.
- REPETIDOR: O novo comando `filter.defaults` apaga todas as regras por tipo, desliga o filtro (`packet.filter off`) e repõe o período (60 s) e os limites por tamanho de hash (`64/32/21`), sem reiniciar.
- REPETIDOR (preview, instável): Com a mesma flag, adicionado `set filter.unknown off|deny|rate <soft> <hard>`, que bloqueia ou limita os floods cujo último salto não consta da lista de vizinhos. Todos os vizinhos desconhecidos partilham a mesma quota, que usa o período de `filter.period`. Os floods recebidos directamente do emissor e os pacotes directos passam sempre, porque não indicam quem os transmitiu. Se a primeira cópia de um pacote vier de um vizinho desconhecido e for descartada, uma cópia posterior de um vizinho conhecido continua a ser reencaminhada. Com a lista de vizinhos vazia, por exemplo após um reinício, tudo é reencaminhado; `set filter.unknown.strict on` aplica a regra também nesse caso. Ambos começam `off`, exigem `set packet.filter on` e são repostos por `filter.defaults`. `get filter.unknown` mostra a regra, o número de vizinhos e os contadores.
- REPETIDOR: Adicionado `set discover.neighbors.interval <horas>` (6-168, `0` por omissão, ou seja, desligado), que repete automaticamente o pedido `discover.neighbors`. Com o filtro de vizinhos desconhecidos activo, o repetidor envia também um pedido entre 30 e 60 s após o arranque, porque a lista de vizinhos está então vazia.
- REPETIDOR: Com a flag de build `LUSOFW_PACKET_FILTER` (activa por omissão), o SNR de cada vizinho passa a ser uma média móvel, em que cada nova recepção pesa 1/8. Antes, era mostrado o último valor. Os floods reencaminhados por um vizinho passam também a actualizar o seu SNR e a hora em que foi ouvido, o que reinicia o prazo de 48 h. Só contam os hashes de 2 ou 3 bytes que correspondam a um único vizinho. Um flood nunca adiciona vizinhos à lista: para isso é necessário um advert directo ou uma resposta de descoberta.

- RÁDIO: Com a flag de build `LUSOFW_TEMP_RECAL` (activa por omissão), o rádio é recalibrado quando a temperatura da placa varia 5 °C. A temperatura é lida de hora a hora e a variação é confirmada 15 s depois. A recalibração nunca interrompe uma emissão nem uma recepção, e o noise floor volta a estabilizar em cerca de 60 s. Aplica-se a placas nRF52 e ESP32 com rádios SX126x, LLCC68 ou LR11x0. O comando `set temp.recal on|off` (`on` por omissão) liga ou desliga a recalibração.

- REPETIDOR: Cada actualização passa a definir `path.hash.mode` a `2` (hashes de caminho de 3 bytes, antes 2), `flood.max` a `32` (antes 64) e `flood.max.advert` a `6` (antes 8). Um valor definido manualmente mantém-se até à actualização seguinte.
- REPETIDOR: A actualização desliga o `cad` uma única vez. Se o ligar depois da actualização, mantém-se ligado.
- REPETIDOR: A actualização define `int.thresh` a `auto` uma única vez e substitui qualquer valor guardado, incluindo `0`. Um valor definido depois da actualização mantém-se.
- CLIENTE: A actualização aplica uma única vez as mesmas predefinições de rádio do repetidor: desliga o `cad`, define `int.thresh` a `auto` e, nas placas SX1262, repõe `agc.reset.interval` a `0`. Substitui qualquer valor guardado, incluindo um `int.thresh` a `0`. Um valor definido depois da actualização mantém-se.

### Correcções
- RÁDIO: O reset do AGC deixa de poder parar o nó durante cerca de 9 s. O firmware podia acordar o rádio cedo demais depois do sleep, e cada comando seguinte esperava 1 s. Após essa paragem, a correcção do bloqueio do AGC no SX1262 também se perdia até ao reset seguinte. O problema afectava os rádios SX126x, LLCC68 e STM32WL com `agc.reset.interval` ou com `temp.recal`, que está activo por omissão. Com o pior atraso forçado num ProMicro e num T114, o nó parou em 6/6 resets antes da correcção e em 0/300 depois dela. Portado do PR [meshcore-dev/MeshCore#4068](https://github.com/meshcore-dev/MeshCore/pull/4068).
- RÁDIO: O reset do AGC deixa de cortar pacotes a meio da recepção. O firmware guardava o estado do pacote anterior e podia concluir que o canal estava livre. Num banco a SF7, com resets a cada 0,4 s em vez dos 4 s mínimos, o repetidor perdeu 49/750 pacotes antes da correcção e 6/2500 depois dela. Sem resets, perdeu 8/1750. Aplica-se aos rádios SX126x, LLCC68, STM32WL e LR11x0.
- DOCS: As FAQ deixam de recomendar `set agc.reset.interval 4` nas placas SX1262. O lusofw já inclui a correcção do bloqueio do AGC, e cada reset apaga o histórico do noise floor.
- REPETIDOR: Nas placas SX1262, a actualização repõe `agc.reset.interval` a `0` uma única vez, para retirar o valor `4` que as FAQ recomendavam. Um valor definido depois da actualização mantém-se. As placas com outros rádios conservam o valor guardado.
- RÁDIO: Com `agc.reset.interval` activo, o nó salta o reset do AGC se recebeu um pacote válido no último intervalo. Cada reset apaga o histórico do noise floor. Num banco com um ProMicro e um T114, com tráfego contínuo e um intervalo de 4 s, houve 2 resets em vez de 12 em cerca de 2 minutos. As leituras do noise floor com um desvio superior a 3 dB passaram de 20/280 para 0/280. A perda de pacotes não mudou. O nó faz pelo menos um reset por hora, porque um receptor preso com pouco ganho ainda pode ouvir um vizinho forte. Não muda nada com o valor por omissão, `0`. Adaptado do PR [meshcore-dev/MeshCore#3752](https://github.com/meshcore-dev/MeshCore/pull/3752).
- RÁDIO: Um sinal forte fora do canal deixa de bloquear o receptor do SX1262 no ganho mínimo. O nó ficava surdo até a recepção reiniciar. A correcção aplica-se agora a todas as placas SX1262 (antes, apenas a seis variants) e usa o registo `0x8A3`, como o driver da ST para o STM32WL. O upstream usa o `0x8B5` por omissão. Num banco com um T114 e um ProMicro, o bloqueio ocorreu em 67/68 ensaios sem correcção e em 0/68 com qualquer dos registos. Com uma portadora adjacente activa, o nó recebeu 97/120 pacotes fracos com `0x8A3` e 55/120 com `0x8B5`. A flag de build `SX126X_REGISTER_PATCH` escolhe o registo (`2` = `0x8A3`, `1` = `0x8B5`, `0` = nenhum). Portado dos PR [meshcore-dev/MeshCore#3824](https://github.com/meshcore-dev/MeshCore/pull/3824) e [#4187](https://github.com/meshcore-dev/MeshCore/pull/4187).
- REPETIDOR: Cada vizinho expira 48 h depois de ter sido ouvido pela última vez (advert directo ou resposta de descoberta). Esse prazo passa a ser medido com o tempo de funcionamento e não com a hora do relógio. Antes, um acerto do relógio após o arranque podia apagar da lista vizinhos ouvidos minutos antes.
- RÁDIO: O cálculo do noise floor deixa de usar o histórico da frequência anterior quando os parâmetros de rádio mudam, incluindo com `tempradio`. Antes, com `int.thresh` activo, um canal livre podia ser considerado ocupado durante cerca de 30 s, ou indefinidamente se o ruído subisse mais de 14 dB. As leituras de `-125` e `-126` dBm voltam a contar; sem elas, num canal muito silencioso o floor ficava em `0` e a verificação de canal não detectava nenhum sinal. Logo após o arranque, uma única janela com ruído deixa de subir o floor.
- RÁDIO: O sinalizador de erro `ERR_EVENT_PKT_EXPIRED` (pacote expirado na fila de transmissão) passa do bit 3 para o bit 4 de `err_events`. O upstream MeshCore reservou o bit 3 para `ERR_EVENT_WATCHDOG_RESET`, e um cliente que descodifique as estatísticas com o mapa do upstream mostrava uma expiração como um reset do watchdog.
- RÁDIO: O timeout de canal ocupado deixa de forçar a transmissão ao fim de 4 s. O pacote permanece na fila e o nó volta a verificar o canal após o atraso habitual. O sinalizador de timeout mantém-se; a expiração da fila continua a limitar a espera. Num banco com dois WSL3 a 433.175 MHz, um companion SF9 começou a emitir dentro do pacote SF10 de um gerador em 9/10 ensaios com RSSI e 9/10 com RSSI+CAD antes da alteração, e em 0/10 em ambos depois dela; os tempos de emissão foram medidos com um RTL-SDR.
- RÁDIO: Com a flag de build `LUSOFW_PACKET_FILTER` (activa por omissão), o nó descarta pacotes recebidos corrompidos. O cabeçalho LoRa tem apenas um checksum de 5 bits. Quando um erro no ar apaga o bit "CRC presente", os rádios SX126x, LR11x0 e LR2021 não verificam o CRC do payload e o RadioLib entrega o pacote como válido. O repetidor reencaminhava-o com um CRC novo e os nós seguintes aceitavam-no. Desde a sincronização com o v1.19.0, essa verificação é feita pelo upstream. A flag descarta os pacotes cifrados cujo texto cifrado não é múltiplo de 16 bytes, o que apanha pacotes já corrompidos antes de chegarem ao nó. Esta verificação corre antes do encaminhamento directo, para que um repetidor não retransmita um pacote em trânsito que nunca chegaria a decifrar, e aplica-se apenas ao payload V1. Num registo de campo, cerca de 6% dos pacotes recebidos tinham bits trocados ou comprimentos inválidos.
- DUTY CYCLE: Com a flag de build `LUSOFW_DUTY_WINDOW` (activa por omissão), o limite de duty cycle passa a usar uma janela deslizante de 1 h com slots de 1 min, em vez do token bucket. O token bucket permitia até ~2× o limite em qualquer hora e cada envio podia exceder o orçamento. Num T114 com `set dutycycle 10`, o SDR mediu 721 s de emissão numa hora (20%) com o token bucket e 358 s (10%) com a janela. Depois de gastar o limite da hora, o nó fica em silêncio até expirarem os slots mais antigos (até 60 min).
- DUTY CYCLE: Os floods reencaminhados só podem usar 90% do limite de duty cycle. Os restantes 10% ficam reservados para os pacotes do próprio nó (ACK, respostas e adverts) e para os pacotes directos. Antes, um repetidor sobrecarregado deixava de responder aos comandos de administração até expirarem os slots mais antigos: numa simulação com 20% de carga e `set dutycycle 10`, a percentagem de comandos confirmados em 30 s passou de 44% para 100%. O novo comando `set dutycycle.reserve <0-50>` altera a reserva.
- CLI: Os comandos `set flood.max`, `flood.max.unscoped`, `flood.max.advert`, `flood.advert.interval`, `advert.interval`, `bridge.delay`, `bridge.baud`, `bridge.channel`, `extra.sf`, `tempradio` e `setperm` recusam valores que não sejam um número inteiro válido. Antes, `set flood.max abc` ou `set flood.max 256` guardava `0`, respondia `OK` e o repetidor deixava de reencaminhar floods.
- CLI: `set bridge.source` aceita `rx`, `tx`, `logRx` e `logTx` e recusa qualquer outro valor. Antes, `set bridge.source logRx` respondia `OK`, mas seleccionava `logTx`.
- REPETIDOR: Os pacotes recebidos pela ponte (RS232, ESP-NOW ou nRF52) passam a ter SNR 0. Antes, mantinham o SNR de um pacote anterior sem relação, que aparecia na lista de vizinhos, nos traces e nas respostas de descoberta.
- REPETIDOR: A ponte sem fios nRF52 deixa de poder ficar cerca de 23,7 dias sem transmitir. Acontecia a partir dos 24,9 dias após o arranque, ou após o último adiamento por canal ocupado, e a recepção continuava a funcionar. Reiniciar a ponte não resolvia o problema e, a partir dessa altura, podia provocá-lo. Problema [comunicado no PR do upstream](https://github.com/meshcore-dev/MeshCore/pull/3514#issuecomment-8138821481).
- CLI: `set dutycycle` aceita apenas 10-100%. No reinício, o firmware limitava sem aviso os valores abaixo de 10% a 10% (`af` 9). A 1%, os pacotes expiravam na fila (60 s) antes de poderem ser enviados.
- REPETIDOR: A migração de 2026.9.1 passa a ligar o RX boosted gain também nas placas SX1262 e SX1268 em que era ignorada: Xiao S3, Tenstar C3, Nibble Zero Connect, R1 Neo, Heltec MeshPocket V2, GAT562, LilyGo T-Beam 1W, Generic E22 e Meshadventurer. Os nós que já correm a 2026.9.1 ou posterior mantêm o valor guardado.
- REPETIDOR: Numa instalação nova, o tier 3 é aplicado depois da migração de predefinições. Antes, a migração de 2026.7.1 repunha os atrasos do upstream e o `get tier` reportava `3` com valores errados. Os nós já afectados são corrigidos automaticamente no arranque, de acordo com o tier guardado.
- CLIENTE: Repostos os hashes de caminho de 2 bytes (`path_hash_mode=1`) como predefinição em instalações novas, conforme anunciado na 2026.7.1. A predefinição perdeu-se na reescrita dos prefs do companion. Nos companions com prefs guardados, a actualização define este valor uma única vez e substitui o anterior. Um valor definido depois da actualização mantém-se.
- LILYGO T-LORA V2.1-1.6: Removido o botão de utilizador (`PIN_USER_BTN`, GPIO0), inexistente nesta placa. Um GPIO0 flutuante podia ser lido como pressão longa e desligar o repetidor (`Powering Off`) logo após o arranque.

#### Build e Configuração

- BUILD: Removidos os nomes de advert específicos de cada variant. Repeaters, room servers e sensores usam `lusofw-<FIRMWARE_VERSION>` como nome inicial.
- BUILD: Cada release inclui um UF2 de apagamento de flash para as placas nRF52 suportadas: Heltec T114, ProMicro, RAK3401, RAK4631, SenseCAP Solar e Xiao nRF52. Copiado para a drive UF2, apaga a flash interna de `0xD4000` até ao bootloader em `0xF4000`, onde estão os dois sistemas de ficheiros. Nas placas com flash QSPI, apaga também todo o chip externo. No fim, reinicia para a drive UF2, pronto para uma instalação limpa.
- BUILD: Adicionados os ambientes `*_repeater_bridge_nrf52` para RAK4631, RAK3401, Heltec T114 (com e sem ecrã), Heltec T096, Xiao nRF52, SenseCAP Solar, ProMicro e Wio Tracker L1.
- CI: Adicionados os variants `*_repeater_bridge_nrf52` das placas nRF52 que também têm ponte RS232 (RAK4631, Heltec T114 com e sem ecrã, Heltec T096, Xiao nRF52, SenseCAP Solar e ProMicro), e também da RAK3401, aos fluxos de trabalho de pré-lançamento e de lançamento.
- BUILD: Adicionado o ambiente `heltec_v4_r8_repeater_bridge_espnow` para o repetidor Heltec V4 R8 com ponte ESP-NOW.
- BUILD: O ambiente `Heltec_v3_repeater_bridge_espnow` volta a compilar. Faltava-lhe a flag `-I src/helpers/ui/server`, necessária desde a sincronização com o MeshCore v1.19.0, e a compilação falhava com `UITask.h: No such file or directory`.
- BUILD: Os ambientes `WioTrackerL1_repeater`, `WioTrackerL1_room_server` e `WioTrackerL1_kiss_modem` voltam a compilar. Faltava-lhes a biblioteca `stevemarple/MicroNMEA`, e a compilação falhava com `MicroNMEA.h: No such file or directory`. A biblioteca passa para a secção base `[WioTrackerL1]`.
- BUILD: Os repetidores STM32WL (Wio-E5, Wio-E5 mini, Tiny Relay, Nucleo WL55JC, LilyGo T3 STM32 e RAK3x72) voltam a compilar. O firmware excedia os 224 KB de flash disponíveis, pelo que estas placas deixam de incluir as regiões automáticas (`LUSOFW_AUTO_REGIONS`). As regiões, a potência e o duty cycle têm de ser configurados manualmente. O repetidor LilyGo T3 STM32 compila também sem logs de debug e a sua variante com INA219 não inclui o filtro de pacotes (`LUSOFW_PACKET_FILTER`). Na RAK3x72, faltava definir `LORA_TX_POWER`, agora com o valor 22.
- TESTES: O teste `test_companion_node_prefs` volta a compilar e a correr no ambiente `native`.
- DEVCONTAINER: Adicionados GitHub CLI e extensão C/C++; actualizadas a configuração e as extensões do Claude Code.

## [v2026.9.2] - 26/09/2026

Baseado em MeshCore v1.17.1
main@d92964352441e53b93e8667b802e04f6e072b39e

#### Build e Configuração

- BUILD: Desactivado o modo stealth (`LUSOFW_STEALTH_MODE`), que tinha ficado activo por engano na versão anterior.
- CI: Adicionado o variant `heltec_v4_repeater_bridge_rs232` aos fluxos de trabalho de pré-lançamento e de lançamento.

## [v2026.9.1] - 23/09/2026

Baseado em MeshCore v1.17.1
main@d92964352441e53b93e8667b802e04f6e072b39e

### Funcionalidades

- REPETIDOR: Atribuição automática de regiões geográficas a partir das coordenadas guardadas nas preferências do nó.
- REPETIDOR: O ecrã de arranque e de encerramento do Heltec T114 passa a apresentar o logótipo colorido RGB565 de Portugal, igualando o comportamento do companion radio.
- RÁDIO: Novo modo automático para o limiar de interferência (`set int.thresh 255`, `get int.thresh` responde `auto`), guardado pela flag de build `LUSOFW_RADIO_AUTO_THRESH`.
- CLIENTE: O limiar de interferência RSSI (listen-before-talk) passa a ser aplicado no companion radio; até agora estava fixo em 0 (desligado). A preferência `int_thr` é agora persistida nos prefs e, com a flag `LUSOFW_RADIO_AUTO_THRESH`, instalações novas e actualizações sem valor guardado ficam em modo automático (`255`, limiar derivado do SF em vigor); um `0` explicitamente guardado mantém a função desactivada.
- REPETIDOR: Adicionada protecção de adverts (`LUSOFW_ADVERT_PROTECT`): o advert de cada repetidor remoto é repetido no máximo uma vez a cada 12 horas (por chave pública); os adverts duplicados continuam a ser processados localmente, mas já não são retransmitidos. Motivado por firmware muito antigo que entra frequentemente em boot loop e gera advert storms durante horas.
- REPETIDOR: A atribuição automática de regiões em Portugal cria `#pt-433` para 433 MHz e `#pt-868` para 868 MHz, como filhas de `#pt`.
- REPETIDOR: Adicionado perfil de tier persistente com `set tier <0-3>` e `get tier`. Cada nível aplica os valores de `rxdelay`, `txdelay` e `direct.txdelay` adequados a infra-estrutura, cobertura regional, cobertura local ou uso pessoal/interior; instalações novas e migrações usam o nível 3. O comando `get role` do upstream volta a reportar a função do firmware (p. ex. `repeater`).
- REPETIDOR: A detecção de loops (`loop.detect`) passa a utilizar sensibilidade moderada (`LOOP_DETECT_MODERATE`) por predefinição, em vez de mínima.

### Segurança

- REPETIDOR: A sincronização de hora por rede aceita agora correcções do relógio em qualquer direcção (incluindo para trás).
- REPETIDOR: Adicionado limite de sanidade contra saltos impossíveis para a frente (timekeeper com bug ou comprometido).

### Correcções

- RÁDIO: O noise floor passa a ser a mediana das últimas 30 janelas de 2 s. Com a média da última janela, um sinal interferente contínuo subia o floor e a verificação de canal deixava de o ver ao fim de 2 s. `int.thresh auto` passa a ser um limiar fixo de 6 dB acima do floor em vez da tabela por SF (8 a 16 dB); a variação do floor não depende do SF. `set int.thresh auto` é aceite na CLI. Num T114 a 433.175 MHz com uma portadora a +7 dB sobre o floor, a versão anterior adiou 0 de 12 emissões; esta adiou 5 de 6.

- RÁDIO: A verificação de canal ocupado (listen before talk) lê o RSSI três vezes, com 4 ms de intervalo, e considera o canal ocupado se qualquer leitura exceder o limiar. Uma única leitura caía num mínimo do sinal interferente e deixava passar emissões com o canal ocupado.

- RÁDIO: O cálculo do noise floor ignora as amostras RSSI de `-127` dBm. O SX1262 devolve `-127` durante alguns ms depois de `startReceive()` ou de uma emissão, antes de ter uma medição real; o upstream incluía esse valor na média e baixava o floor até 1 dB na janela seguinte.

- CLIENTE: A página inicial do GPS agora fica oculta no carrossel quando nenhum GPS é detectado na porta série no arranque, em vez de aparecer sempre quando `ENV_INCLUDE_GPS` está activado.
- REPETIDOR: Corrigido o envio de flood adverts: agora respeita o `default_scope` e o modo de hash de caminho (`path_hash_mode` nas preferências).
- REPETIDOR: Removida a redução probabilística de flood adverts.
- REPETIDOR: Corrigido um *buffer overflow* no acumulador de comandos série.
- NRF52: Limpo o registo de retenção GPREGRET (0) no arranque e antes do SYSTEMOFF, evitando que um valor mágico de DFU residual faça o dispositivo arrancar no modo bootloader.
- RÁDIO: Em placas com amplificador de potência externo (LilyGo T-Beam 1W), a derivação regulamentar da UE passa a subtrair o ganho documentado do PA do limite de potência conduzida de cada sub-banda (`LUSOFW_TX_PA_GAIN`); a potência entregue no conector da antena deixa de exceder o limite da banda em cerca de 10 dB.
- REPETIDOR: Os limitadores de cadência (pedidos anónimos e descoberta de vizinhos) reancoram a janela quando o relógio dá um salto para trás (correcção do timekeeper), em vez de negarem as respostas durante todo o delta da correcção.
- REPETIDOR: O tempo limite do `tempradio` satura em 35 791 minutos (o máximo representável no temporizador interno), em vez de sofrer overflow aritmético e colapsar a janela para cerca de 2 segundos.
- REPETIDOR: Um ficheiro `/regions2` existente mas ilegível ou truncado (por exemplo, por perda de alimentação durante a gravação) passa a ser reportado no arranque, em vez de carregar silenciosamente um mapa parcial; a ausência do ficheiro (instalação nova) mantém-se silenciosa.
- RÁDIO: A preferência `int.thresh` deixa de ser reposta em cada mudança de versão do firmware: um limiar configurado pelo utilizador é preservado entre actualizações. A migração única anterior a 2026.9.1, que instala o modo automático (255) quando não havia valor guardado, mantém-se.
- REPETIDOR: Os atrasos de transmissão e recepção (`rxdelay`, `txdelay` e `direct.txdelay`) deixam de ser repostos em cada mudança de versão do firmware, preservando o perfil de tier (`tier`) configurado ou eventuais ajustes manuais.

#### Melhorias

- CLIENTE: Extraídos para `src/lusofw/` os módulos comuns `BootScreen` (logótipo de arranque), `BatteryCurve` (curva de descarga LiPo) e `SmartAdverts` (agendamento determinístico de adverts), eliminando código duplicado entre as UIs; sem alteração de comportamento.
- RÁDIO: Os logs de RSSI/CAD em `isChannelActive()` e o log de conclusão de TX no `Dispatcher` passaram a estar guardados pela flag `LUSOFW_RADIO_DEBUG`.
- CLI: Adicionada a leitura do motivo de arranque do ESP32 (`get pwrmgt.bootreason`).
- CLI: Reforçada a cópia segura de strings no tratamento de comandos.
- RÁDIO: Ajustado o atraso de retentativa CAD para um intervalo entre 120 e 360 ms.

#### Observabilidade

- DISPATCHER: Adicionados logs de debug para conclusão de TX.
- ESTATÍSTICAS: Removidos parâmetros não usados na formatação de respostas.

#### Build e Configuração

- BUILD: Adicionadas as flags `LUSOFW_LIPO_CURVE` e `LUSOFW_BOOT_LOGO_PT`, que permitem reverter a curva de bateria LiPo e o logótipo de arranque para o comportamento upstream sem editar código.
- BUILD: Convertidos os blocos mortos `#if 0` das UIs (ui-new/ui-orig) em guards nomeados e removido código de referência duplicado.
- BUILD: `examples/simple_room_server/MyMesh.cpp` revertido para o conteúdo upstream: novas instalações de room server passam a utilizar o intervalo de flood advert predefinido do MeshCore (47 h); as instalações existentes não são afectadas.
- BUILD: Removidas divergências cosméticas face ao conteúdo upstream e normalizados os fins-de-linha CRLF nos variants `minewsemi_me25ls01` e `wio_wm1110`, reduzindo conflitos em futuras sincronizações.
- BUILD: Adicionada a variável `DISABLE_DEBUG` ao processo de build.
- BUILD: Reorganizadas as build flags no platformio.ini.
- BUILD: Adicionado o ambiente de build da ponte RS232 (`heltec_v4_repeater_bridge_rs232`) para o Heltec v4.

### Notas

- REPETIDOR: Em qualquer mudança de versão do firmware, as preferências `cad`, `loop.detect`, `path.hash.mode`, `flood.advert.interval`, `advert.interval` e `advert_loc_policy` são repostas para os valores predefinidos do firmware; os valores definidos pelo utilizador são descartados.

## [v2026.7.1] - 01/07/2026

Baseado em MeshCore v1.16.0
main@e8d3c53ba1ea863937081cd0caad759b832f3028

### Funcionalidades

- Adicionado suporte para o sensor de temperatura/humidade SHTC3 (endereço I²C fixo 0x70) no gestor de sensores de ambiente.
- Adicionados smart adverts: agendamento determinístico e resistente a colisões dos flood adverts numa janela deslizante de 23h, em que o slot de cada nó é derivado do nome e da chave pública, com jitter em cada ciclo.
- Desactivado o filtro probabilístico de reencaminhamento por salto (`P(h)=0.308^(hops-1)`), que descartava aleatoriamente flood adverts à medida que se propagavam.
- Implementado o listen-before-talk por hardware com Channel Activity Detection (CAD) antes de cada emissão, activo por omissão (cherry-pick do PR #1727 do upstream).
- A detecção de loops passa a estar activa por omissão, com a sensibilidade `LOOP_DETECT_MINIMAL` (antes estava desligada).
- Os pacotes de saída passam a expirar e a ser descartados quando excedem a idade máxima na fila (`MAX_PACKET_QUEUE_AGE_MS`).
- Reposto em 1.0 o factor de airtime (duty cycle) por omissão, ou seja, um duty cycle de 50%, revertendo a definição anterior, que causava problemas relacionados com a internacionalização.
- O ecrã inicial do repetidor passa a apresentar a carga da bateria em percentagem, para que a energia restante possa ser lida de relance.
- O modo de hash de caminho do repetidor passa a ser de 2 bytes por omissão (`path_hash_mode=1`), em vez de 1 byte.

### Cliente

- Implementado o listen-before-talk por hardware com Channel Activity Detection (CAD) antes de cada emissão, activo por omissão (cherry-pick do PR #1727 do upstream).
- O logótipo de arranque do T114 passa a ser desenhado como imagem RGB true-color na resolução nativa do painel (192×54).
- Reduzido o ícone do indicador de bateria do T114 para 16×8 píxeis lógicos.
- A fonte do ST7789 no T114 passa a ser a DejaVu Sans UI.
- O modo de hash de caminho do cliente passa a ser de 2 bytes por omissão (`path_hash_mode=1`), em vez de 1 byte.

### Segurança

- Corrigida uma vulnerabilidade de replay na hora de rede; são rejeitados os timestamps da fonte de tempo que não sejam mais recentes do que o último aceite.
- Passa a distinguir-se a sincronização inicial (apenas para a frente) da sincronização de manutenção (±60s), em substituição da lógica simétrica de ±30s, que permitia recuar o relógio.

### Melhorias

- Actualizadas as ligações para o site do MeshCore e a colocação do logótipo na interface e nos ecrãs de arranque.

### Manutenção

- Adicionado o argumento `--upload ` ao `build.sh`, para compilar e carregar o firmware num único comando.
- Aumentado o limite de jobs paralelos do GitHub Actions e actualizadas as dependências do PlatformIO.
- Removida do código a funcionalidade `ENABLE_CONSENSUS_TIME_SYNC`.

## [v2026.5.2] - 25/05/2026

Baseado em MeshCore v1.15.0
main@ecd0cfc1c133aad93e65257f002151591f6bcfd9

### Funcionalidades

- Adicionado suporte para o tipo de ponte do Seeed P1 Pro
- A redução de adverts “01” fica restrita aos repetidores

## [v2026.5.1] - 22/05/2026

Baseado em MeshCore v1.15.0
main@ecd0cfc1c133aad93e65257f002151591f6bcfd9

### Funcionalidades

- Actualizado o esquema de versões para o formato ano.mês.release (por exemplo, 2026.5.1)
- Incluído o preâmbulo LoRa mais longo #1954, para melhorar o desempenho a 868MHz em Portugal
- Reduzida a taxa de adverts de 3 para 1 dentro da janela de difusão permitida
- Impedidos os adverts de repetidores móveis identificados com (01)

## [v0.0.7] - 01/04/2026

Baseado em MeshCore v1.14.1
main@467959cc3bfc884e5f3425caac89453a450151b6

### Funcionalidades

- Aumentado o factor de airtime por omissão para 9.0 (visa um duty cycle de ~10%)
- Definido `flood_advert_interval` por omissão em 24 horas (em vez de desactivado)
- Os temporizadores de flood advert são agendados apenas quando `flood_advert_interval` é superior a 0
- Adicionada a migração de predefinições sensível à versão, com registo persistente da versão do firmware
- Durante a migração, são aplicadas apenas as predefinições mais recentes do que a versão guardada
- `radio.lna` passa a chamar-se `radio.rxgain`, a usar com `get` e `set`
- Adicionado suporte rs232 para o Xiao NRF52 (serial1, rx(7), tx(6))

## [v0.0.6] - 06/03/2026

Baseado em MeshCore v1.14.0
dev@3fe2dd7f48733fe77da7549cd24ef28bf07e1e5a

### Funcionalidades

- Desactivado por omissão o intervalo de advert (era de 2 minutos)
- Desactivado por omissão o intervalo de flood advert (era de 12 horas)
- Activado o listen before talk com um limiar de interferência de 14
- Refactorizado `buildAdvertData` para usar as preferências quando o suporte de GPS não está activado
- Definida a preferência de detecção de loops por omissão com sensibilidade mínima
- Adicionado 0x01 aos prefixos de hash de identidade reservados

------

## [v0.0.5] - 04/03/2026

Baseado no upstream MeshCore dev@3e5522fcded70751c5a06ad1183b3eb1821397fd.

### Funcionalidades

- Adicionada a sincronização de hora com um mestre, que usa um timekeeper de rede para sincronizar os relógios dos rádios
- A sincronização de hora por consenso passa a ser opcional e está desactivada por omissão (substituída pela sincronização com o timekeeper)
- A sincronização com o timekeeper aceita apenas timestamps de uma identidade de confiança específica
- A sincronização com o timekeeper aplica-se a pacotes com comprimento de caminho < 8 e timestamps posteriores a 2026
- Melhorado o algoritmo de consenso de tempo com uma abordagem de média aparada, para rejeitar melhor os valores atípicos
- A sincronização de hora passa a distinguir a sincronização inicial (para a frente, sem limite) da sincronização de manutenção (limite de ±60s)
- Alargada a recolha de amostras de sincronização de hora para aceitar adverts até 8 saltos (eram 4)
- O filtro de flood adverts passa a aplicar-se a todos os tipos de advert que não sejam CHAT nem NONE (antes apenas REPEATER)
- Aumentado o buffer de amostras de sincronização de hora de 8 para 16 amostras
- Melhorados os logs de debug, com formatação DateTime legível

### Build e Configuração

- Adicionada a flag de build `ENABLE_MASTER_TIME_SYNC` (activa por omissão)
- Desactivado `ENABLE_CONSENSUS_TIME_SYNC` por omissão (pode ser reactivado se necessário)

### Devcontainer

- Adicionada a feature Bun ao ambiente de desenvolvimento
- Alterada a montagem USB de volume para device passthrough
- Adicionada a instalação da opencode CLI

------

## [v0.0.4] - 22/02/2026

Baseado no upstream MeshCore dev@bbc5f0c11a1fbf613cac4f10525cfe60699c7373.

### Funcionalidades

- Nova melhoria da lógica do limitador de flood adverts do repetidor,

------

## [v0.0.3] - 21/02/2026

Baseado no upstream MeshCore dev@bbc5f0c11a1fbf613cac4f10525cfe60699c7373.

### Funcionalidades

- Corrigidos erros no limitador de flood adverts do repetidor,

------

## [v0.0.2] - 19/02/2026

Baseado no upstream MeshCore dev@bbc5f0c11a1fbf613cac4f10525cfe60699c7373.

### Funcionalidades

- Activados os sensores AHTx0
- Corrigido um erro de compilação do Heltec v4
- Sincronização de hora por consenso na rede, com base nos dados dos adverts
- Limitado o reencaminhamento de pacotes flood advert pelo repetidor através de uma redução probabilística
- Limitados os flood adverts do repetidor à janela de manutenção entre as 02:00 e as 06:00

### Comandos CLI

- `get flood.advert.base`
- `set flood.advert.base <0-1>`: por omissão 0.308f

------

## [v0.0.1] - 13/02/2026

Baseado no upstream MeshCore dev@3f33455b4d96426b2f8b462b48ff1d4e31de1bf8.

### Funcionalidades

- Alterada a configuração por omissão para usar a banda de frequência dos 433 MHz
- Configurado o modo de ponte desactivado por omissão
- Desactivada a funcionalidade de advertising durante a inicialização do sistema
- Desactivadas todas as funcionalidades e interfaces de sensores, excepto BME280, BMP280 e INA3221
- Activadas na CLI as definições de boosted gain para módulos de rádio SX126X (LNA)
- Aplicados os limites de duty cycle com o algoritmo token bucket
- Implementado o suporte de hardware para os módulos de sensores do T114
- Os vizinhos com mais de 48h passam a ser removidos automaticamente.
- A região #portugal é adicionada e definida como flood por omissão.

### Comandos CLI

- `get radio.lna`: Obtém o estado do boosted gain do SX126X (on/off)
- `set radio.lna <on|off>`: Define o estado do boosted gain do SX126X (on/off)

### Notas

A plataforma T114 passa a ser compatível com sensores I2C, com a seguinte configuração de pinos:
 1. VCC (3v3)
 2. GND
 3. GPIO8 (SCL)
 4. GPIO7 (SDA)
