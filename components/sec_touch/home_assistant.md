# Home Assistant

Home assistant has the problem that all fans show their speed as percentage. But we do not have percentage values, we have levels from `0` to `11`. From which some of those values are special ones.

By default a fan is in [split mode](readme.md#bulb-split-mode): the slider holds levels 1–6 and the special modes 7–11 are in the preset dropdown.

HA reports the `percentage` attribute as a truncated integer ([percentage table](readme.md#percentages-in-home-assistant)). In custom cards, get the level with `round(percentage / percentage_step)`: it works in both fan modes.

Selecting presets will carry the fan speed/percent to their corresponding level. In split mode, selecting `Normal` preserves the current slider level when it is already within `1`-`6`, and only clamps invalid values into that range. In [eleven-speed mode](readme.md#eleven-speed-mode-deprecated), selecting `Normal` puts the speed to 1.

If you prefer full control you can also build a custom card (examples below).

## Custom HA Cards

| Custom card | Slider Card | Button Card |
|---|---|---|
| [lovelace-mushroom](https://github.com/piitaya/lovelace-mushroom) | yes | yes |
| [lovelace-card-mod](https://github.com/thomasloven/lovelace-card-mod) | yes | yes |
| [custom-card-features](https://github.com/Nerwyn/custom-card-features) (formerly service-call-tile-feature) | yes | — |
| [button-card](https://github.com/custom-cards/button-card) | — | yes |
| [decluttering-card](https://github.com/custom-cards/decluttering-card) | — | yes |

Both cards work in split mode and in eleven-speed mode without changes.

### What the cards show

| Pair | Level buttons | State text (Button Card) | Slider label |
|---|---|---|---|
| Normal, on at level N | N solid | `On` | `Speed N` |
| Normal, off | last level grey | `Off` | `Off` |
| Automatik Zeit, program runs level 1–6 | N ringed, with a clock | `Auto · Speed N` | `Auto · Speed N`, striped |
| Automatik Zeit, program runs level 0 | none | `Auto · Off` | `Auto · Off` |
| Automatik Zeit, program runs Burst, Automatic Humidity or Automatic CO2 | none | `Auto · <level name>` | `Auto · <level name>` |
| Automatik Zeit, no switch time enabled, or two at the same time | none | `Auto · None`, `Auto · Conflict` | same |
| Automatik Zeit, running level not known | none | `Auto` | `Auto` |
| Another special mode | none | `On` | the preset's name |

Solid means you set this level; the ring means the program runs it.

- **Leaving Automatik Zeit:** pressing a level button or moving the slider sets that level and ends Automatik Zeit.
- **Going back:** pick the preset `Automatic Time`.

### Running level sensor (recommended)

Without a sensor the cards take the running level from the fan, which can't tell them everything. With the pair's [Running level sensor](readme.md#time-program-live-state) they show what the sensor says in every case below:

| In Automatik Zeit | Without the sensor, split mode | Without the sensor, eleven-speed mode |
|---|---|---|
| The program runs Burst, Automatic Humidity or Automatic CO2 | **wrong:** marks the fan's last level (level 1 if it had none) | `Auto` |
| No switch time enabled, or two at the same time | **wrong:** same | `Auto` |
| Running level not known yet | **wrong:** same | `Auto` |
| The fan has `follow_time_program: false` | **wrong:** same, whatever the program runs | `Auto` |

1. Add the sensor to the pair in your ESPHome YAML. The entry also adds the pair's switch times to HA ([configuration](../../.specs/time-programs.md#configuration)).

   ```yaml
   sec_touch:
     time_programs:
       - fan_number: 1
         running_level:
           name: "Running level fan 1"
   ```

2. Pass its entity ID to the card:

   | Card | Where |
   |---|---|
   | Slider Card | between the quotes of `running_level_sensor = ''` in the slider's `label` |
   | Button Card | the variable `RUNNING_LEVEL_ENTITY_ID` of each card |

### Slider Card
This one is made for a Sections board.

If you are using the configuration written above, you just need to search and replace `fan_1` with the corresponding fan number to get more cards.

<div class="text-center">
  <img src="images/ha-slider-card.png" alt="Slider Card: Normal at level 3, and Automatik Zeit running level 3, level 0 and Burst" />
</div>

Preview from the design prototype; on your dashboard the theme decides colours and fonts.

<details>
  <summary>Click to see the Slider Card Code</summary>

  ```yaml
type: grid
cards:
  - type: heading
    heading_style: title
    heading: Heading
    card_mod:
      style: |
        .container .title {
           color: transparent !important;
        }

        .container .title:after {
          content: "{{ states('sensor.esp_ventilation_controller_label_fan_1') }}";
          position: absolute;
          left: 0px;
          color: var(--primary-text-color);
        }
  - type: custom:mushroom-fan-card
    entity: fan.esp_ventilation_controller_fan_1
    show_percentage_control: false
    fill_container: false
    icon_animation: true
    collapsible_controls: false
    secondary_info: last-updated
    primary_info: state
    grid_options:
      columns: 3
      rows: 2
    layout: vertical
    hold_action:
      action: more-info
    card_mod:
      style:
        mushroom-state-info$: |
          .primary {
            color: transparent !important;
            position: relative;
          }
          .primary:after {
            content: "{{ 'Unknown' if state_attr('fan.esp_ventilation_controller_fan_1', 'percentage') | int(0) == 255 else 'Off' if states('fan.esp_ventilation_controller_fan_1') == 'off' else 'On' }}";
            position: absolute;
            left: 0px;
            color: var(--primary-text-color);
            width:100%
          }
  - features:
      - style: dropdown
        type: fan-preset-modes
      - type: custom:service-call
        entries:
          - type: slider
            range:
              - "{{ state_attr('fan.esp_ventilation_controller_fan_1', 'percentage_step') | round(2, 'floor') }}"
              - "{{ (state_attr('fan.esp_ventilation_controller_fan_1', 'percentage_step') | round(2, 'floor') * 6) | round(2) }}"
            step: "{{ state_attr('fan.esp_ventilation_controller_fan_1', 'percentage_step') | round(2, 'floor') }}"
            tap_action:
              action: perform-action
              target:
                entity_id:
                  - fan.esp_ventilation_controller_fan_1
              confirmation: false
              perform_action: fan.set_percentage
              data:
                percentage: |
                  {{ value | int  }}
            unit_of_measurement: '%'
            label: >-
              {%- set running_level_sensor = '' -%}
              {%- set fan = 'fan.esp_ventilation_controller_fan_1' -%}
              {%- set preset = state_attr(fan, 'preset_mode') -%}
              {%- set level = (state_attr(fan, 'percentage') | float(0) /
              state_attr(fan, 'percentage_step') | float(100)) | round | int -%}
              {%- set fan_level = 'level ' ~ level if level >= 1 and level <= 6 else 'unknown' -%}
              {%- if preset == 'Automatic Time' -%}
                {%- if running_level_sensor -%}
                  {%- set running = states(running_level_sensor) or 'unknown' -%}
                {%- elif is_state(fan, 'off') -%}
                  {%- set running = 'off' -%}
                {%- else -%}
                  {%- set running = fan_level -%}
                {%- endif -%}
                {%- if running in ['unknown', 'unavailable', 'not running'] -%}
                  Auto
                {%- else -%}
                  Auto · {{ running | replace('level', 'Speed') | replace('off', 'Off')
                  | replace('none', 'None') | replace('conflict', 'Conflict') }}
                {%- endif -%}
              {%- elif not is_state(fan, 'on') -%}
                {{ states(fan) | capitalize }}
              {%- elif preset == 'Normal' and fan_level != 'unknown' -%}
                {{ fan_level | replace('level', 'Speed') }}
              {%- elif preset == 'Normal' -%}
                On
              {%- else -%}
                {{ preset }}
              {%- endif -%}
            value_template: >-
              {{ (render(config.label).split('Speed ')[1] or 0) | int *
              state_attr('fan.esp_ventilation_controller_fan_1', 'percentage_step') }}
            styles: |
              {% set label = render(config.label) %}
              .label { display: inline-flex; }
              {% if 'Speed' in label %}
              .background { background: var(--feature-color); }
              .thumb { visibility: visible; }
              {% endif %}
              {% if 'Auto · Speed' in label %}
              .thumb .active {
                inset-inline-end: 0;
                background: repeating-linear-gradient(135deg, var(--feature-color) 0 8px, color-mix(in srgb, var(--feature-color) 65%, white) 8px 16px);
              }
              {% endif %}
            thumb: flat
    type: tile
    entity: fan.esp_ventilation_controller_fan_1
    grid_options:
      columns: 9
      rows: 3
    icon_tap_action:
      action: none
    tap_action:
      action: none
    hold_action:
      action: none
    card_mod:
      style: |
        ha-card {
         height: auto !important;
        }
        .container .content {
          padding-bottom: 4px;  
        }
        .container .content > *{
          display:none;
        }
column_span: 1

```

</details>


### Button Card
The headers are standard Home Assistant Heading cards.

Two-part setup, both in the dashboard's raw configuration:

1. **Step 1:** the shared `sec_touch_fan_button` template, under `button_card_templates:` (once).
2. **Step 2:** the `decluttering-card` template that uses it, under `decluttering_templates:`. Each fan button is just its name and level.

Updating from an older version of this page? Replace both.

<div class="text-center">
  <img src="images/ha-button-card.png" alt="Button Card: Normal at level 3, and Automatik Zeit running level 3, level 0 and Burst" />
</div>

Preview from the design prototype; on your dashboard the theme decides colours and fonts.

<details>
  <summary>Step 1 — Add to your HA button_card_templates config (once)</summary>

```yaml
button_card_templates:
  sec_touch_fan_button:
    variables:
      level: 1
      running_level_entity: ''
      # 'set': you set this level, 'last': off, this was the last level, 'running': the program runs it
      # button-card before 7.0.0 evaluates variables alphabetically: this name must sort after the two above
      shown: |
        [[[
          if (!entity) return '';
          const { percentage, percentage_step, preset_mode } = entity.attributes;
          const isFanLevel = Math.round(percentage / percentage_step) === variables.level;
          if (preset_mode === 'Automatic Time') {
            const isRunning = variables.running_level_entity
              ? states[variables.running_level_entity]?.state === `level ${variables.level}`
              : entity.state === 'on' && isFanLevel;
            return isRunning ? 'running' : '';
          }
          if (!isFanLevel) return '';
          if (entity.state === 'off') return 'last';
          return preset_mode === 'Normal' ? 'set' : '';
        ]]]
    # button-card before 7.0.0 needs this to redraw when only the sensor changes
    triggers_update:
      - '[[[ return variables.running_level_entity; ]]]'
    icon: "[[[ return variables.shown === 'running' ? 'mdi:clock-outline' : 'mdi:fan'; ]]]"
    tap_action:
      action: call-service
      service: fan.set_percentage
      data:
        entity_id: '[[[ return entity.entity_id; ]]]'
        percentage: '[[[ return Math.floor(variables.level * entity.attributes.percentage_step); ]]]'
    styles:
      card:
        - border-radius: 12px
        - padding: 12px
        - font-weight: bold
        - box-shadow: "[[[ return variables.shown === 'running' ? '0 0 0 2px var(--accent-color)' : 'var(--ha-card-box-shadow, none)'; ]]]"
        - background-color: |
            [[[
              return {
                set: 'var(--accent-color)',
                last: 'var(--disabled-color)',
                running: 'color-mix(in srgb, var(--accent-color) 15%, var(--card-background-color))',
              }[variables.shown] ?? 'var(--card-background-color)';
            ]]]
      icon:
        - color: "[[[ return variables.shown === 'set' ? 'white' : 'var(--primary-text-color)'; ]]]"
      name:
        - color: "[[[ return variables.shown === 'set' ? 'white' : 'var(--primary-text-color)'; ]]]"
```

</details>

<details>
  <summary>Step 2 — Decluttering card template</summary>

```yaml
sec_touch_fan_control_template:
  default:
    - RUNNING_LEVEL_ENTITY_ID: ''
  card:
    square: false
    type: grid
    columns: 1
    cards:
      - type: horizontal-stack
        cards:
          - type: custom:mushroom-fan-card
            entity: '[[FAN_ENTITY_ID]]'
            show_percentage_control: false
            fill_container: true
            icon_animation: true
            collapsible_controls: false
            secondary_info: last-updated
            primary_info: state
            layout: vertical
            hold_action:
              action: more-info
            card_mod:
              style:
                mushroom-state-info$: |
                  .primary {
                    font-size: 0 !important;
                    white-space: normal !important;
                  }
                  .primary::after {
                    font-size: var(--card-primary-font-size);
                    content: "
                    {%- set running_level_sensor = '[[RUNNING_LEVEL_ENTITY_ID]]' -%}
                    {%- set fan = '[[FAN_ENTITY_ID]]' -%}
                    {%- set level = (state_attr(fan, 'percentage') | float(0) /
                    state_attr(fan, 'percentage_step') | float(100)) | round | int -%}
                    {%- if is_state_attr(fan, 'preset_mode', 'Automatic Time') -%}
                      {%- set fan_level = 'level ' ~ level if level >= 1 and level <= 6 else 'unknown' -%}
                      {%- if running_level_sensor -%}
                        {%- set running = states(running_level_sensor) or 'unknown' -%}
                      {%- elif is_state(fan, 'off') -%}
                        {%- set running = 'off' -%}
                      {%- else -%}
                        {%- set running = fan_level -%}
                      {%- endif -%}
                      {%- if running in ['unknown', 'unavailable', 'not running'] -%}
                        Auto
                      {%- else -%}
                        Auto · {{ running | replace('level', 'Speed') | replace('off', 'Off')
                        | replace('none', 'None') | replace('conflict', 'Conflict') }}
                      {%- endif -%}
                    {%- else -%}
                      {{ states(fan) | capitalize }}
                    {%- endif -%}
                    ";
                  }
          - features:
              - type: fan-preset-modes
                style: dropdown
            type: tile
            entity: '[[FAN_ENTITY_ID]]'
            features_position: bottom
            vertical: false
            tap_action:
              action: none
            hide_state: true
            name: Preset
            icon_tap_action:
              action: none
      - square: false
        type: grid
        columns: 6
        cards:
          - type: custom:button-card
            template: sec_touch_fan_button
            name: '1'
            entity: '[[FAN_ENTITY_ID]]'
            variables:
              level: 1
              running_level_entity: '[[RUNNING_LEVEL_ENTITY_ID]]'
          - type: custom:button-card
            template: sec_touch_fan_button
            name: '2'
            entity: '[[FAN_ENTITY_ID]]'
            variables:
              level: 2
              running_level_entity: '[[RUNNING_LEVEL_ENTITY_ID]]'
          - type: custom:button-card
            template: sec_touch_fan_button
            name: '3'
            entity: '[[FAN_ENTITY_ID]]'
            variables:
              level: 3
              running_level_entity: '[[RUNNING_LEVEL_ENTITY_ID]]'
          - type: custom:button-card
            template: sec_touch_fan_button
            name: '4'
            entity: '[[FAN_ENTITY_ID]]'
            variables:
              level: 4
              running_level_entity: '[[RUNNING_LEVEL_ENTITY_ID]]'
          - type: custom:button-card
            template: sec_touch_fan_button
            name: '5'
            entity: '[[FAN_ENTITY_ID]]'
            variables:
              level: 5
              running_level_entity: '[[RUNNING_LEVEL_ENTITY_ID]]'
          - type: custom:button-card
            template: sec_touch_fan_button
            name: '6'
            entity: '[[FAN_ENTITY_ID]]'
            variables:
              level: 6
              running_level_entity: '[[RUNNING_LEVEL_ENTITY_ID]]'

```

</details>

<details>
  <summary>Click to see the Button Card Usage Code</summary>

```yaml
type: custom:decluttering-card
template: sec_touch_fan_control_template
variables:
  - FAN_ENTITY_ID: fan.esp_ventilation_controller_dachboden
  - RUNNING_LEVEL_ENTITY_ID: sensor.esp_ventilation_controller_running_level_dachboden # optional
card_mod:
  style: |
    div#root {
      background: var(--ha-card-background,var(--card-background-color,#fff));
      padding: 1em;
      border-radius: var(--ha-card-border-radius, 12px);
      border-width: var(--ha-card-border-width, 1px);
      border-color: var(--ha-card-border-color, var(--divider-color, #e0e0e0));
      border-style: solid;
    }

```
</details>
