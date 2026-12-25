/* Display only. Preserve wire values, numeric fields, units and unknown PRG text. */
#include <string.h>
static const struct {const char *es,*en;} translations[]={
#ifdef N57_BMW_LIST_TEXT /* menu entry and BMW lists */
    {"Averias de este motor: usa BMW Diagnostics","Faults of this engine: use BMW Diagnostics"},
    {"Este motor no da estos valores","This engine does not provide these values"},
    {"No se pudo iniciar el servicio","Could not start service"},
    {"Segunda centralita de motor","Second engine ECU"},
    {"Vista grafica","Graphic view"},
    {"Registro CSV","CSV log"},
    {"Leyendo...","Reading..."},
    {"Siguiente","Next"},
    {"Anterior","Previous"},
    {"Inactiva","Inactive"},
    {"Averias","Fault codes"},
    {"Volver","Back"},
    {"AVISO","WARNING"},
#endif
    {"Ausente guardado","Stored, inactive |"},
    {"Presente guardado","Active, stored |"},
    {"mg/ciclo","mg/cycle"},
    {"Arriba/abajo: indicador   Der: asignar favorito   Izq: cambiar hueco","Up/down: gauge   Right: set favorite   Left: change slot"},
    {"Falta perfil ECU verificado / no se consulta el motor","No verified ECU profile / engine not queried"},
    {"Girar: seleccionar   Pulsar: abrir   Izq/der: pagina","Turn: select   Press: open   Left/right: page"},
    {"Error de conexion o respuesta invalida / ver log CFW","Connection error or invalid response / see CFW log"},
    {"Trabajo ECU rechazado / reintentando identificacion","ECU job rejected / retrying identification"},
    {"Escala normalizada 0-100%  /  ventana de 5 minutos","Normalized scale 0-100%  /  5-minute window"},
    {"Conexion ECU perdida / reintentando identificacion","ECU disconnected / retrying identification"},
    {"Identificacion recibida / perfil aun sin verificar","Identity received / profile not yet verified"},
    {"Registro detenido: almacenamiento no disponible","Logging stopped: storage unavailable"},
    {"Se requiere perfil e identidad ECU verificados","Verified ECU profile and identity required"},
    {"Lectura no disponible / respuesta rechazada","Read unavailable / response rejected"},
    {"Sin respuesta de la ECU / poner contacto","No reply from the ECU / switch the ignition on"},
    {"Servicio de diagnosis no disponible","Diagnosis service unavailable"},
    {"Identificando ECU","Identifying ECU"},
    {"ECU identificada / valores de solo lectura","ECU identified / read-only data"},
    {"Operacion anterior pendiente de confirmar","Previous operation pending"},
    {"Etapa de salida del cilindro 2 defectuosa","Cylinder 2 output stage faulty"},
    {"Registro desactivado: error de escritura","Logging disabled: write error"},
    {"ECU sin perfil de lectura compatible","No compatible ECU read profile"},
    {"Registros exportados a USB / CFW_DATA","Logs exported to USB / CFW_DATA"},
    {"Erfasster Wert der Lufttemperatur an de","Air temperature"},
    {"HSFZ ACK recibido / sin respuesta ECU","HSFZ ACK received / no ECU response"},
    {"Girar: condiciones   Pulsar: volver","Turn: scroll   Press: back"},
    {"Longitud de condiciones inesperada","Unexpected freeze frame length"},
    {"No se pudieron exportar registros","Could not export logs"},
    {"Temperatura aire tras intercooler","Air temperature after intercooler"},
    {"Temperatura antes del catalizador","Pre-catalyst temperature"},
    {"Sin codigos devueltos por la ECU","No fault codes returned by ECU"},
#ifndef N57_PRODUCTION
    {"DEMO - sin conexion al vehiculo","DEMO - vehicle offline"},
#endif
#ifndef N57_PRODUCTION
    {"DEMO: ningun codigo real leido","DEMO: no real fault codes read"},
#endif
    {"No se pudieron guardar ajustes","Could not save settings"},
    {"Centralita de precalentamiento","Glow plug module"},
    {"Sin identificacion verificada","Identity not verified"},
    {"AVISO PERSONAL / refrigerante","CUSTOM WARNING / coolant"},
    {"Abgasdruck vor Partikelfilter","Exhaust pressure before DPF"},
    {"Kraftstofftemperatur (1 Byte)","Fuel temperature"},
    {"Reiniciar maximos de sesion","Reset session peaks"},
    {"Aviso personal refrigerante","Coolant warning"},
    {"Falta perfil ECU verificado","No verified ECU profile"},
    {"Sin ACK ni respuesta valida","No ACK or valid response"},
#ifndef N57_PRODUCTION
    {"N57 3.0 / datos simulados","N57 3.0 / simulated data"},
#endif
    {"Registro CSV: desactivado","CSV logging: off"},
    {"EGR - control de posicion","EGR - position control"},
    {"Valvula demasiado abierta","Valve too far open"},
    {"Presion antes de admision","Pre-intake pressure"},
    {"Exportar registros a USB","Export logs to USB"},
    {"HSFZ rechazo la peticion","HSFZ rejected request"},
    {"Sin tabla de condiciones","No freeze frame table"},
    {"AVISO PERSONAL / aceite","CUSTOM WARNING / oil"},
    {"ECU rechazo la peticion","ECU rejected request"},
    {"TAS rechazo la peticion","TAS rejected request"},
    {"Registro CSV: activado","CSV logging: on"},
    {"AVISO PERSONAL / turbo","CUSTOM WARNING / boost"},
    {"Masa aire por cilindro","Air mass per cylinder"},
    {"Sollluftmasse (1 Byte)","Target air mass"},
    {"Aviso personal aceite","Oil warning"},
    {"Sin maximo registrado","No peak recorded"},
    {"Detalle no disponible","Details unavailable"},
    {"Calentador cilindro 2","Cylinder 2 glow plug"},
    {"Aktueller Gang intern","Current gear"},
    {"Aviso personal turbo","Boost warning"},
    {"Inyeccion solicitada","Requested injection"},
    {"EGR mando solicitado","Requested EGR duty"},
    {"Temperatura ambiente","Ambient temperature"},
    {"Turbo objetivo abs.","Target boost (abs.)"},
    {"ECU sin identificar","ECU not identified"},
    {"Estado regeneracion","Regeneration state"},
    {"EGR mando de salida","EGR output duty"},
    {"Posicion palomillas","Swirl flap position"},
    {"Desde regeneracion","Since regeneration"},
    {"Leyendo detalle...","Reading details..."},
    {"Admision absoluta","Intake pressure (abs.)"},
    {"Potencia estimada","Estimated power"},
    {"EGR posicion real","Actual EGR position"},
    {"CENTRALITA MOTOR","ENGINE CONTROL UNIT"},
    {"Maximo de sesion","Session peak"},
    {"Circuito abierto","Open circuit"},
    {"Presion ambiente","Ambient pressure"},
    {"Diferencial DPF","DPF pressure drop"},
    {"Diferencial DPF filtrado","DPF pressure drop filtered"},
    {"Diferencial DPF sin corregir","DPF pressure drop uncorrected"},
    {"Rail max. 10 ms","Peak rail pressure 10 ms"},
    {"Turbo relativo","Boost (gauge)"},
    {"Rail objetivo","Target rail pressure"},
    {"Refrigerante","Coolant"},
    {"Leer averias","Read fault codes"},
    {"Potencia: CV","Power: PS"},
    {"Potencia: kW","Power: kW"},
    {"Estado motor","Engine state"},
    {"Atmosferica","Atmospheric pressure"},
    {"Caudal aire","Air flow"},
    {"Entrada DPF","DPF inlet"},
    {"Regenerando","Regeneration"},
    {"TURBO / BAR","BOOST / BAR"},
    {"desactivado","off"},
    {"Mando turbo","Boost control"},
    {"Conduccion","Driving"},
    {"Acelerador","Accelerator"},
    {"Avance encendido","Ignition advance"},
    {"Lambda banco 1","Lambda bank 1"},
    {"Lambda banco 2","Lambda bank 2"},
    {"Mariposa","Throttle"},
    {"Baja presion gasolina","Low fuel pressure"},
    {"Gasolina","Petrol"},
    {"Presentacion: relojes","Layout: gauges"},
    {"Presentacion: digital","Layout: digital"},
    {"Presentacion: barras","Layout: bars"},
    {"Presentacion: minima","Layout: minimal"},
    {"Correccion","Correction"},
    {"Testigo si","Warning lamp on"},
    {"Testigo no","Warning lamp off"},
    {"Diagnosis","Diagnostics"},
    {"Par motor","Engine torque"},
    {"Inyeccion","Injection"},
    {"Velocidad","Speed"},
    {"Graficas","Charts"},
    {"Admision","Intake"},
    {"favorito","favorite"},
    {"Inactiva","Inactive"},
    {"Presente","Present"},
    {"guardado","stored"},
    {"Mariposa","Throttle"},
    {"Ajustes","Settings"},
    {"Ausente","Not present"},
    {"Bateria","Battery"},
    {"Aceite","Oil"},
    {"Escape","Exhaust"},
    {"Hollin","Soot"},
    {"Ceniza","Ash"},
    {"Origen","Source"},
    {"Activa","Active"},
    {"estado","status"},
    {"Motor","Engine"},
    {"veces","occurrences"},
    {"de 3","of 3"},
    {"CV","PS"},
#ifdef N57_BMW_LIST_TEXT
    {"Desde","From"},
#endif
};
static int letter(char c){return (c>='a' && c<='z') || (c>='A' && c<='Z');}
static const char *display_text(const char *s,int spanish,char *out,size_t cap)
{
 size_t i,n=0;
 if(spanish || !s || !*s)return s;
 while(*s && n+1<cap){
  if(letter(*s)){
   for(i=0;i<sizeof translations/sizeof translations[0];i++){
    const char *key=translations[i].es;
    size_t k;
    if(*s!=*key)continue;
    k=strlen(key);
    if(!strncmp(s,key,k) && !letter(s[k])){
     const char *v=translations[i].en;
     while(*v && n+1<cap)out[n++]=*v++;
     s+=k;break;
    }
   }
   if(i<sizeof translations/sizeof translations[0])continue;
   while(letter(*s) && n+1<cap)out[n++]=*s++;
  }else out[n++]=*s++;
 }
 out[n]=0;
 return out;
}
