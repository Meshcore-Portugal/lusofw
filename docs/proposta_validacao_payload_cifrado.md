# Proposta ao LusoFW: rejeitar comprimentos cifrados inválidos antes do encaminhamento

## Título sugerido

`fix(mesh): reject malformed ciphertext lengths before forwarding`

## Descrição para a proposta

Um repetidor pode retransmitir uma trama com comprimento cifrado não múltiplo
de 16. A validação em `Utils::MACThenDecrypt()` protege a decifragem local,
mas o tráfego direto em trânsito pode ser encaminhado antes dessa chamada.
No percurso flood, a ausência de chave ou a falha de decifragem também não
impede, por si só, o encaminhamento.

Esta alteração valida os comprimentos dos sete tipos cifrados V1 no início
de `Mesh::onRecvPacket()`, antes dos ramos direct/flood, dos filtros de flood,
da deduplicação e da leitura do payload. Pacotes com um campo cifrado vazio,
incompleto ou desalinhado devolvem `ACTION_RELEASE`. Por exemplo, GRP_TXT com
18 bytes de payload (3 de prefixo + 15 cifrados) passa a ser rejeitado;
com 19 bytes (3 + 16) continua elegível para encaminhamento.

`Packet::hasValidEncryptedPayloadLength()` desconta os prefixos específicos:

| Tipos | Prefixo não cifrado, incluindo MAC | Regra |
| --- | --- | --- |
| REQ, RESPONSE, TXT_MSG, PATH | 2 hashes + MAC = 4 bytes | 16 × n bytes cifrados, n ≥ 1 |
| ANON_REQ | hash + chave pública + MAC = 35 bytes | 16 × n bytes cifrados, n ≥ 1 |
| GRP_TXT, GRP_DATA | hash do canal + MAC = 3 bytes | 16 × n bytes cifrados, n ≥ 1 |

A subtração usa um inteiro com sinal para rejeitar prefixos truncados sem
underflow. A proteção existente em `MACThenDecrypt()` mantém-se. Não são
necessárias chaves. A validação não autentica conteúdo nem verifica o MAC.

ACK, ADVERT, TRACE, MULTIPART, CONTROL, RAW_CUSTOM e tipos desconhecidos não
recebem esta restrição AES. As versões futuras não são interpretadas com os
offsets V1; a rejeição de versões não suportadas continua a pertencer ao
Dispatcher. Não há alteração do formato de transmissão ou da configuração.

## Validação

- Suite host com o código real de receção/encaminhamento: 15 540 combinações
  de tipos cifrados, comprimentos, rotas e larguras de hash, todas aprovadas.
- Verifica que pacotes inválidos não chegam à deduplicação, pesquisa de chaves
  ou decisão de encaminhamento; pacotes alinhados em trânsito continuam a passar.
- Teste de regressão confirmado: uma cópia temporária sem o novo guard no
  início de `onRecvPacket()` falha na expectativa de descarte.
- Compilação nRF52840 e geração de ZIP/UF2 aprovadas. Imagem da aplicação
  termina em `0x755C8`, abaixo da reserva ExtraFS em `0xD4000`.
- Sem validação RF em bancada nem upload para equipamento.

Comandos reproduzíveis em `test/host_encrypted_payload/README.md`.

## Âmbito do patch

Preparado sobre `85eb123bc7bdee4af419c40cec8dbebfd2239c96`.
O patch exportado contém apenas `src/Packet.h`, `src/Packet.cpp`, `src/Mesh.cpp`
e `test/host_encrypted_payload/`. Não inclui a integração DX-LR30, alterações
de rádio, bootloader ou diagnósticos específicos da placa.

Antes de submeter, aplicar e executar os testes sobre o ramo oficial de destino;
a compatibilidade com alterações posteriores à base indicada ainda não foi
verificada. Esta proposta foi preparada localmente e não foi publicada.
