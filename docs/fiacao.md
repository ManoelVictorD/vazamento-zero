# Fiação e instalação — Vazamento Zero

> Instalação hidráulica é trabalho de encanador e a parte elétrica
> exige cuidado redobrado: água e eletricidade não combinam. Este guia
> descreve o desenho; ele não substitui profissional habilitado.

## Ordem hidráulica

```
Rua/concessionária
      │
 Registro geral (manual, existente)
      │
      ├── Bypass manual (registro em paralelo, normalmente FECHADO)
      │         │  (só para manutenção — se ficar aberto, não há proteção)
 Sensor YF-S201 (seta do fluxo apontando para a casa)
      │
 Válvula solenoide NC 1/2" 12 V DC (normalmente fechada, uso contínuo)
      │
    Casa
```

- Sensor **antes** da válvula: com a válvula fechada, o sensor lê zero
  e o detector limpa — por isso a reabertura exige confirmação, nunca
  é automática.
- Respeite a seta de fluxo do YF-S201 e instale com o eixo na
  horizontal conforme o fabricante. Rosca 1/2" BSP; use veda-rosca.
- Pressão: confira a pressão da rede/caixa contra a especificação da
  válvula (válvula solenoide direta x servoassistida: servoassistida
  exige pressão mínima para fechar — em caixa d'água baixa, prefira
  ação direta).

## Ligações elétricas

| Componente | Ligação |
|---|---|
| YF-S201 vermelho | 5 V (do ESP32 ou fonte) |
| YF-S201 preto | GND comum |
| YF-S201 amarelo (sinal) | GPIO 34 (entrada, interrupção) |
| MOSFET IRLZ44N gate | GPIO 26 via resistor 220 Ω; pull-down 10 kΩ p/ GND |
| MOSFET drain | fio da válvula (12 V −) |
| Válvula outro fio | +12 V da fonte isolada |
| Diodo 1N4007 | em paralelo com a válvula (catodo no +12 V) — flyback |
| Buzzer ativo | GPIO 25 |
| LED verde / vermelho | GPIO 2 / GPIO 4 via resistor 220 Ω |
| Botão confirmar | GPIO 0 para GND (pressionar 3 s reabre) |
| ESP32 | USB 5 V ou regulador da fonte 12 V; GND comum com a fonte |

```
Fonte 12 V isolada ── +12 V ──► válvula NC ──► drain MOSFET IRLZ44N
                                        │              │
                                   diodo 1N4007     source ── GND
                                   (catodo +12 V)      gate ◄── 220 Ω ◄── GPIO 26
                                                          pull-down 10 kΩ p/ GND
```

## Segurança elétrica e da água

1. **Válvula 12 V DC, nunca 127/220 V na tubulação.** Fonte isolada
   (não use fonte sem isolamento galvânico).
2. **Normalmente fechada + uso contínuo:** ela fica energizada com a
   casa em uso normal. Válvula comum de máquina de lavar esquenta e
   queima — confira "continuous duty" na especificação.
3. **Fail-safe:** sem energia, a mola fecha a válvula e a casa fica
   sem água. O pull-down no gate garante fechada durante o boot/reset
   do ESP32 (pino flutuante nunca abre a válvula).
4. **Caixa IP65**, eletrônica acima do nível da tubulação, prensa-cabos
   para baixo (gota não entra), longe de respingo direto.
5. **Teste de aceitação** antes de confiar:
   - torneira aberta por 35 min → corte automático + buzzer;
   - desligar a fonte → válvula fecha;
   - ao ligar, a válvula nasce fechada: botão por 3 s → abre;
     comando MQTT sem `confirm` → não reabre;
   - bypass manual fechado e conferido.
6. **Manutenção:** teste o corte a cada poucos meses (válvula parada
   pode travar por calcário) e confira o filtro/rotor do sensor.

## Calibração

YF-S201: 450 pulsos/L nominais (7,5 pulsos/s por L/min). Para calibrar:
encha um recipiente de volume conhecido (ex.: 10 L) e compare com o
total do painel/MQTT; ajuste `kPulsesPerLiter` em `firmware/src/flow.h`
e `PULSES_PER_LITER` em `simulator/src/flow.ts` **juntos**. Abaixo de
~1 L/min a leitura é aproximada — o microvazamento é detectado por
persistência (fluxo miúdo que nunca para), não por exatidão.
