// Session-scoped model controls. The Gateway owns catalog policy and provider capabilities.
const text = v => typeof v === 'string' ? v : '';
const array = v => Array.isArray(v) ? v : [];
const ref = (provider, model) => provider && model ? model.startsWith(provider + '/') ? model : provider + '/' + model : '';
const speed = value => value === true ? 'fast' : value === false ? 'standard' : ['auto', 'ultrafast'].includes(value) ? value : '';
const levels = value => array(value).map(v => typeof v === 'string' ? {id: v, label: v} : {id: text(v?.id), label: text(v?.label) || text(v?.id)})
    .filter(v => v.id && v.id.length <= 80).slice(0, 30);

export function modelControls(description, inventory) {
  const session = description?.session ?? description?.row ?? {};
  const selected = ref(text(session.modelProvider || session.activeModelProvider), text(session.model || session.activeModel));
  const list = array(inventory?.models), all = list.map(row => ({
    id: ref(text(row.provider), text(row.id)), name: text(row.name) || text(row.id), provider: text(row.providerName) || text(row.provider),
    manual: row.manualSelectionAllowed !== false, available: row.available !== false, recommended: row.recommended === true,
    effort: levels(row.thinkingLevels), // GPT models name their fast lane as a service tier; Claude models have a flag of their own.
    speed: row.supportsFastMode === true || row.supportsFastMode !== false && array(row.serviceTiers).some(t => ['priority', 'fast'].includes(t)),
    ultrafast: array(row.serviceTiers).includes('ultrafast')
  })).filter(row => row.id);
  const row = all.find(row => row.id === selected);
  return {
    sessionId: text(session.sessionId), selected, label: text(session.modelDisplayName) || row?.name || text(session.model),
    revision: text(session.sessionModelRevision), models: all.filter(row => row.manual || row.id === selected),
    effort: Array.isArray(session.thinkingLevels) ? levels(session.thinkingLevels) : row?.effort ?? [],
    thinking: text(session.thinkingLevel), thinkingDefault: text(session.thinkingDefault) || text(list.find(m => ref(text(m.provider), text(m.id)) === selected)?.thinkingDefault),
    fast: speed(session.fastMode), effectiveFast: speed(session.effectiveFastMode),
    speed: row?.speed === true, ultrafast: row?.speed === true && row.ultrafast === true
  };
}

export function makeModelPatch(controls, field, value) {
  if (field === 'model') {
    if (value === null) return {model: null};
    const model = controls.models.find(row => row.id === value && row.manual && row.available);
    if (model) return {model: model.id};
  } else if (field === 'effort') {
    if (value === null || controls.effort.some(row => row.id === value)) return {thinkingLevel: value};
  } else if (field === 'speed') {
    if (value === null) return {fastMode: null};
    if (controls.speed && ['standard', 'fast', 'auto'].includes(value)) return {fastMode: value === 'auto' ? value : value === 'fast'};
    if (controls.ultrafast && value === 'ultrafast') return {fastMode: value};
  }
  throw Error('unsupported');
}
