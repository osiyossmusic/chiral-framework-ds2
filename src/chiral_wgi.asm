; SPDX-License-Identifier: LGPL-3.0-only
; Copyright (c) 2026 Osi & Yoss Music
; Donde el juego ya tiene la lectura de un mando de Xbox por Windows.Gaming.Input (rbp+60h) y sus botones en r8d. rbx = objeto del juego. Firma Input.Wgi.Filter.
; Punto y trozo probados en el juego. Hace las dos instrucciones que pisa el salto y vuelve a Input.Wgi.After:
; una excepcion se desenrolla con los datos del juego. Los demas registros volatiles no se usan despues sin escribirse antes.
EXTERN ChiralWgi:PROC
EXTERN g_chiralWgiBack:QWORD
.code
ChiralWgiStub PROC
  mov dword ptr [rbp+68h], r8d
  mov byte ptr [rbx+79h], 1
  and dword ptr [rbx+80h], 0FFFFFFF5h
  push qword ptr [g_chiralWgiBack]
  jmp ChiralWgiBody
ChiralWgiStub ENDP
ChiralWgiBody PROC FRAME
  sub rsp, 28h
  .allocstack 28h
  .endprolog
  lea rcx, [rbp+60h]
  mov edx, dword ptr [rbx+170h]
  call ChiralWgi
  mov r8d, dword ptr [rbp+68h]
  add rsp, 28h
  ret
ChiralWgiBody ENDP
END
