; SPDX-License-Identifier: LGPL-3.0-only
; Copyright (c) 2026 Osi & Yoss Music
; Los tres sitios por donde el juego mira a quien alcanza un ataque: explosion, golpe en esfera y golpe con algo en la mano. Firmas Attack.Blast, Attack.Sphere y Attack.Capsule.
; Cada punto esta unas instrucciones despues del comienzo de su funcion, donde los datos siguen en sus registros (rcx contexto, rdx punto, r8 otro extremo, xmm2 o xmm3 radio):
; el comienzo lo comprueban otros mods byte a byte, y no se toca. Se guardan los registros volatiles, se apunta y se vuelve al trozo que MinHook guardo.
; La direccion de vuelta (ese trozo) va a la pila y se vuelve con ret. Ninguna excepcion puede salir de ChiralAttack: desde ese trozo no se podria desenrollar.
; Las banderas no se guardan: en los tres puntos nadie las lee antes de volver a escribirlas (la ultima escritura es el xor rax, rsp de la proteccion de la pila).
EXTERN ChiralAttack:PROC
EXTERN g_chiralAttackBack:QWORD
.code
ATTACK MACRO n
ChiralAttackStub&n PROC
  push qword ptr [g_chiralAttackBack + n*8]
  jmp ChiralAttackBody&n
ChiralAttackStub&n ENDP
ChiralAttackBody&n PROC FRAME
  sub rsp, 0B8h
  .allocstack 0B8h
  .endprolog
  movaps [rsp+20h], xmm0
  movaps [rsp+30h], xmm1
  movaps [rsp+40h], xmm2
  movaps [rsp+50h], xmm3
  movaps [rsp+60h], xmm4
  movaps [rsp+70h], xmm5
  mov [rsp+80h], rcx
  mov [rsp+88h], rdx
  mov [rsp+90h], r8
  mov [rsp+98h], r9
  mov [rsp+0A0h], rax
  mov [rsp+0A8h], r10
  mov [rsp+0B0h], r11
  mov ecx, n
  lea rdx, [rsp+20h]
  call ChiralAttack
  movaps xmm0, [rsp+20h]
  movaps xmm1, [rsp+30h]
  movaps xmm2, [rsp+40h]
  movaps xmm3, [rsp+50h]
  movaps xmm4, [rsp+60h]
  movaps xmm5, [rsp+70h]
  mov rcx, [rsp+80h]
  mov rdx, [rsp+88h]
  mov r8, [rsp+90h]
  mov r9, [rsp+98h]
  mov rax, [rsp+0A0h]
  mov r10, [rsp+0A8h]
  mov r11, [rsp+0B0h]
  add rsp, 0B8h
  ret
ChiralAttackBody&n ENDP
ENDM
ATTACK 0
ATTACK 1
ATTACK 2
END
