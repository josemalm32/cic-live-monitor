/* Display only. Preserve wire values, numeric fields, units and unknown PRG text. */
#include <string.h>
static const struct {const char *es,*en;} translations[]={
    {"Volver a las pantallas de serie","Back to the standard screens"},
#ifdef N57_BMW_LIST_TEXT /* menu entry and BMW lists */
    {"Este motor no da estos valores","This engine does not provide these values"},
    {"No se pudo iniciar el servicio","Could not start service"},
    {"Segunda centralita de motor","Second engine ECU"},
    {"Vista grafica","Graphic view"},
    {"Registro CSV","CSV log"},
    {"Inactiva","Inactive"},
    {"Averias","Fault codes"},
    {"Volver","Back"},
    {"AVISO","WARNING"},
#endif
    {"mg/ciclo","mg/cycle"},
    {"Arriba/abajo: indicador   Der: asignar favorito   Izq: cambiar hueco","Up/down: gauge   Right: set favorite   Left: change slot"},
    {"Falta perfil ECU verificado / no se consulta el motor","No verified ECU profile / engine not queried"},
    {"Trabajo ECU rechazado / reintentando identificacion","ECU job rejected / retrying identification"},
    {"Escala normalizada 0-100%  /  ventana de 5 minutos","Normalized scale 0-100%  /  5-minute window"},
    {"Conexion ECU perdida / reintentando identificacion","ECU disconnected / retrying identification"},
    {"Registro detenido: almacenamiento no disponible","Logging stopped: storage unavailable"},
    {"Sin respuesta de la ECU / poner contacto","No reply from the ECU / switch the ignition on"},
    {"Servicio de diagnosis no disponible","Diagnosis service unavailable"},
    {"Identificando ECU","Identifying ECU"},
    {"ECU identificada / valores de solo lectura","ECU identified / read-only data"},
    {"Operacion anterior pendiente de confirmar","Previous operation pending"},
    {"Registro desactivado: error de escritura","Logging disabled: write error"},
    {"ECU sin perfil de lectura compatible","No compatible ECU read profile"},
    {"Registros exportados a USB / CFW_DATA","Logs exported to USB / CFW_DATA"},
    {"No se pudieron exportar registros","Could not export logs"},
#ifndef N57_PRODUCTION
    {"DEMO - sin conexion al vehiculo","DEMO - vehicle offline"},
#endif
    {"No se pudieron guardar ajustes","Could not save settings"},
    {"Sin identificacion verificada","Identity not verified"},
    {"AVISO PERSONAL / refrigerante","CUSTOM WARNING / coolant"},
    {"Reiniciar maximos de sesion","Reset session peaks"},
    {"Aviso personal refrigerante","Coolant warning"},
    {"Falta perfil ECU verificado","No verified ECU profile"},
#ifndef N57_PRODUCTION
    {"N57 3.0 / datos simulados","N57 3.0 / simulated data"},
#endif
    {"Registro CSV: desactivado","CSV logging: off"},
    {"Exportar registros a USB","Export logs to USB"},
    {"Importar pantallas del USB","Import screens from USB"},
    {"no hay CFW_DATA/n57-monitor/screens.txt","no CFW_DATA/n57-monitor/screens.txt"},
    {"no es un fichero de pantallas","not a screens file"},
    {"pantallas importadas","screens imported"},
    {"pantallas de serie","standard screens"},
    {"no se pudo guardar","could not save"},
    {"fichero demasiado grande","file too large"},
    {"palabra desconocida","unknown word"},
    {"valor desconocido","unknown value"},
    {"numero incorrecto","wrong number"},
    {"fuera de la pantalla","outside the screen"},
    {"encima de otro elemento","on top of another item"},
    {"escala incorrecta","wrong scale"},
    {"demasiados elementos","too many items"},
    {"titulo incorrecto","wrong title"},
    {"falta contenido","something is missing"},
    {"linea fuera de lugar","line in the wrong place"},
    {"linea","line"},
    {"AVISO PERSONAL / aceite","CUSTOM WARNING / oil"},
    {"Registro CSV: activado","CSV logging: on"},
    {"AVISO PERSONAL / turbo","CUSTOM WARNING / boost"},
    {"Aviso personal aceite","Oil warning"},
    {"Sin maximo registrado","No peak recorded"},
    {"Aviso personal turbo","Boost warning"},
    {"Turbo objetivo abs.","Target boost (abs.)"},
    {"ECU sin identificar","ECU not identified"},
    {"Desde regeneracion","Since regeneration"},
    {"Admision absoluta","Intake pressure (abs.)"},
    {"Potencia estimada","Estimated power"},
    {"Maximo de sesion","Session peak"},
    {"Diferencial DPF","DPF pressure drop"},
    {"Diferencial DPF filtrado","DPF pressure drop filtered"},
    {"Diferencial DPF sin corregir","DPF pressure drop uncorrected"},
    {"Turbo relativo","Boost (gauge)"},
    {"Rail objetivo","Target rail pressure"},
    {"Refrigerante","Coolant"},
    {"Potencia: CV","Power: PS"},
    {"Potencia: kW","Power: kW"},
    {"Atmosferica","Atmospheric pressure"},
    {"Caudal aire","Air flow"},
    {"Entrada DPF","DPF inlet"},
    {"Regenerando","Regeneration"},
    {"TURBO / BAR","BOOST / BAR"},
    {"desactivado","off"},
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
    {"Diagnosis","Diagnostics"},
    {"Par motor","Engine torque"},
    {"Inyeccion","Injection"},
    {"Graficas","Charts"},
    {"Admision","Intake"},
    {"favorito","favorite"},
    {"Inactiva","Inactive"},
    {"Mariposa","Throttle"},
    {"Ajustes","Settings"},
    {"Aceite","Oil"},
    {"Escape","Exhaust"},
    {"Hollin","Soot"},
    {"Ceniza","Ash"},
    {"Origen","Source"},
    {"Activa","Active"},
    {"Motor","Engine"},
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
